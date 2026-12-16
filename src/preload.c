/*
 * preload.c  Background decoding of the HD CGs held by the packs
 *
 * Threading model: the job array, `used`, `budget_full`, `stop`, the
 * generation and `alive` are protected by `mu`. Workers touch nothing else
 * except the completion queue (msgq, itself locked). The store, the stats and
 * the pack layer (pack.c is not thread-safe) belong to the main thread; a job
 * holds a copy of its pack_hit, whose data pointer stays valid for the run.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
*/

#include "config.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#include "sdl_compat.h"
#include "portab.h"
#include "system.h"
#include "cg.h"
#include "hd.h"
#include "pack.h"
#include "qnt.h"
#include "msgqueue.h"
#include "preload.h"
#include "ald_manager.h"
#ifdef HAVE_WEBP
#include "webp.h"
#endif
#ifdef _WIN32
#include <windows.h>
#include <psapi.h>
#endif

#define MAX_WORKERS 8

enum job_state {
	JOB_NONE,      // not covered: the normal path loads it
	JOB_QUEUED,
	JOB_RUNNING,   // a worker is decoding it
	JOB_MAIN,      // the main thread is decoding it
	JOB_DONE,      // decoded (the result is in the queue or in the store)
	JOB_FAILED,
	JOB_SKIPPED,   // does not fit the budget
};

typedef struct {
	int state;
	pack_hit hit;
	size_t expect;   // bytes reserved against the budget
} job;

typedef struct {
	int no;
	cgdata *cg;
	int gen;
	hd_decode_err err;
} result;

static struct {
	bool started, enabled;
	int budget_mb;   // -1: not set
	size_t budget;
	int k;

	SDL_Mutex *mu;
	SDL_Condition *cv;     // a job left RUNNING
	struct msgq *done_q;
	job *jobs;
	int njobs;             // size of jobs[] (highest covered no + 1)
	int next;              // scan position of the workers
	int generation;
	bool stop, budget_full;
	size_t used;           // reserved + stored bytes
	int alive;             // running workers
	SDL_Thread *threads[MAX_WORKERS];
	int nthreads;
	double last_done_ms;

	// Main thread only.
	cgdata **store;
	const uint8_t **store_data;
	uint64_t t0;
	double build_ms;
	int njobs_covered, nstored;
	size_t bytes;
	unsigned done, failed, main_decodes, waits, hits;
	unsigned load_n, hit_n;
	double load_ms_total, load_ms_max, hit_ms_max;
} P = {.budget_mb = -1};

static double elapsed_ms(uint64_t t0) {
	return (double)(SDL_GetPerformanceCounter() - t0) * 1000.0 / (double)SDL_GetPerformanceFrequency();
}

static size_t cg_bytes(const cgdata *cg) {
	size_t n = (size_t)cg->width * cg->height;
	return n * (cg->depth / 8) + (cg->alpha ? n : 0);
}

void preload_set_budget_mb(int mb) {
	P.budget_mb = mb < 0 ? 0 : mb;
}

// Whether a pack hit is decoded directly by hd_pack_cg() (and safe off-thread).
static bool eligible(const pack_hit *hit, int k) {
	if (hit->scale != k || !hit->meta_valid || hit->depth <= 8 || hit->size < 12)
		return false;
#ifdef HAVE_WEBP
	// A WebP over a base CG reads the base through the ALD manager.
	if (webp_checkfmt((uint8_t *)hit->data) && webp_has_base(hit->data, hit->size))
		return false;
#endif
	return true;
}

static size_t expected_bytes(const pack_hit *hit, int k) {
	size_t n = (size_t)hit->w * k * hit->h * k;
	return n * (hit->depth / 8) + (hit->has_alpha ? n : 0);
}

// Reserves `n` bytes against the budget. Caller holds mu.
static bool reserve(size_t n) {
	if (P.used + n > P.budget)
		return false;
	P.used += n;
	return true;
}

// Verifies the payload CRC (the quiet lookup skips it), then decodes. Pure, so
// it runs on the workers; a CRC mismatch is reported as a decode failure and
// the normal path then marks the entry corrupt through pack_lookup().
static cgdata *decode_job(const job *j, hd_decode_err *err) {
	if ((uint32_t)crc32(0, j->hit.data, (uInt)j->hit.size) != j->hit.crc) {
		err->code = HD_DECODE_FAILED;
		return NULL;
	}
	return hd_decode_pack_cg(&j->hit, P.k, err);
}

static void install(int no, cgdata *cg) {
	cg->cached = true;
	cg->refcnt = 0;
	P.store[no] = cg;
	P.store_data[no] = P.jobs[no].hit.data;
	P.bytes += cg_bytes(cg);
	P.nstored++;
	P.done++;
}

static void mark_done(job *j, bool ok) {
	SDL_LockMutex(P.mu);
	if (!ok)
		P.used -= j->expect;
	j->state = ok ? JOB_DONE : JOB_FAILED;
	P.last_done_ms = elapsed_ms(P.t0);
	SDL_SignalCondition(P.cv);
	SDL_UnlockMutex(P.mu);
}

static int worker_main(void *arg) {
	(void)arg;
	for (;;) {
		SDL_LockMutex(P.mu);
		job *j = NULL;
		int gen = P.generation;
		if (!P.stop && !P.budget_full) {
			while (P.next < P.njobs && P.jobs[P.next].state != JOB_QUEUED)
				P.next++;
			if (P.next < P.njobs) {
				job *c = &P.jobs[P.next];
				if (reserve(c->expect)) {
					c->state = JOB_RUNNING;
					j = c;
					P.next++;
				} else {
					P.budget_full = true;
				}
			}
		}
		if (!j) {
			P.alive--;
			SDL_UnlockMutex(P.mu);
			return 0;
		}
		SDL_UnlockMutex(P.mu);

		result *r = calloc(1, sizeof(*r));
		r->no = (int)(j - P.jobs);
		r->gen = gen;
		r->cg = decode_job(j, &r->err);
		bool ok = r->cg != NULL;
		msgq_enqueue(P.done_q, r);
		mark_done(j, ok);
	}
}

void preload_drain(void) {
	if (!P.enabled)
		return;
	while (!msgq_isempty(P.done_q)) {
		result *r = msgq_dequeue(P.done_q);
		if (r->gen != P.generation || r->no >= P.njobs || P.store[r->no]) {
			if (r->cg)
				cgdata_free(r->cg);
		} else if (r->cg) {
			install(r->no, r->cg);
		} else {
			P.failed++;
			hd_decode_warn(r->no, &P.jobs[r->no].hit, P.k, &r->err);
		}
		free(r);
	}
}

static void start_workers(void) {
	int ncpu = SDL_GetNumLogicalCPUCores() - 2;
	int n = ncpu < 1 ? 1 : ncpu > MAX_WORKERS ? MAX_WORKERS : ncpu;
	int queued = 0;
	for (int i = 0; i < P.njobs; i++)
		queued += P.jobs[i].state == JOB_QUEUED;
	if (n > queued)
		n = queued;
	P.nthreads = 0;
	P.stop = false;
	P.budget_full = false;
	P.next = 0;
	P.alive = n;
	for (int i = 0; i < n; i++) {
		P.threads[i] = SDL_CreateThread(worker_main, "CGPreload", NULL);
		if (!P.threads[i]) {
			SDL_LockMutex(P.mu);
			P.alive--;
			SDL_UnlockMutex(P.mu);
			break;
		}
		P.nthreads++;
	}
}

static void stop_workers(void) {
	SDL_LockMutex(P.mu);
	P.stop = true;
	SDL_UnlockMutex(P.mu);
	for (int i = 0; i < P.nthreads; i++)
		SDL_WaitThread(P.threads[i], NULL);
	P.nthreads = 0;
}

// Rebuilds the job list for the current pack layers. Store entries whose
// payload pointer is unchanged are kept; the others are released.
static void build_jobs(void) {
	uint64_t t = SDL_GetPerformanceCounter();
	cgdata **old_store = P.store;
	const uint8_t **old_data = P.store_data;
	int old_n = P.njobs;

	free(P.jobs);
	int n = pack_maxno(DRIFILE_CG);
	P.jobs = calloc(n ? n : 1, sizeof(job));
	P.store = calloc(n ? n : 1, sizeof(cgdata *));
	P.store_data = calloc(n ? n : 1, sizeof(uint8_t *));
	P.njobs = n;
	P.used = 0;
	P.bytes = 0;
	P.nstored = 0;
	P.njobs_covered = 0;
	for (int no = 0; no < n; no++) {
		pack_hit hit;
		if (!pack_lookup_quiet(DRIFILE_CG, no, P.k, &hit) || !eligible(&hit, P.k))
			continue;
		job *j = &P.jobs[no];
		j->hit = hit;
		j->expect = expected_bytes(&hit, P.k);
		j->state = JOB_QUEUED;
		P.njobs_covered++;
		if (no < old_n && old_store && old_store[no] && old_data[no] == hit.data) {
			cgdata *cg = old_store[no];
			old_store[no] = NULL;
			P.store[no] = cg;
			P.store_data[no] = hit.data;
			P.bytes += cg_bytes(cg);
			P.nstored++;
			P.used += j->expect;
			j->state = JOB_DONE;
		}
	}
	// Entries left over belong to the old language (or are out of range).
	for (int no = 0; old_store && no < old_n; no++) {
		cgdata *cg = old_store[no];
		if (!cg)
			continue;
		// A pinned entry is freed by release_cg() once its last user lets go.
		if (cg->refcnt > 0)
			cg->cached = false;
		else
			cgdata_free(cg);
	}
	free(old_store);
	free((void *)old_data);
	P.build_ms = elapsed_ms(t);
}

static void print_stats(void);

void preload_start(void) {
	if (P.started)
		return;
	P.started = true;
#ifdef __EMSCRIPTEN__
	// No pthreads in the browser build: the worker pool cannot run, and the
	// budget would count against the 32-bit wasm heap anyway. CGs decode on demand.
	return;
#endif
	P.k = hd_k();
	P.t0 = SDL_GetPerformanceCounter();
	if (getenv("XSYS35_PRELOAD_STATS") && !strcmp(getenv("XSYS35_PRELOAD_STATS"), "1"))
		atexit(print_stats);

	if (P.budget_mb < 0) {
		const char *env = getenv("XSYS35_PRELOAD_MB");
		if (env && *env) {
			P.budget_mb = atoi(env);
			if (P.budget_mb < 0)
				P.budget_mb = 0;
		} else {
			int quarter = SDL_GetSystemRAM() / 4;
			P.budget_mb = quarter < 4096 ? quarter : 4096;
		}
	}
	if (P.k <= 1 || P.budget_mb <= 0 || pack_maxno(DRIFILE_CG) <= 0)
		return;
	P.budget = (size_t)P.budget_mb << 20;
	P.mu = SDL_CreateMutex();
	P.cv = SDL_CreateCondition();
	P.done_q = msgq_new();
	P.enabled = true;
	build_jobs();
	start_workers();
}

cgdata *preload_get(int no, bool *instant) {
	if (!P.enabled || no < 0 || no >= P.njobs)
		return NULL;
	preload_drain();
	for (int pass = 0; pass < 2; pass++) {
		cgdata *cg = P.store[no];
		if (cg) {
			*instant = pass == 0;
			cg->refcnt++;
			pack_count_hd_direct();
			pack_count_layer_hit(P.jobs[no].hit.from_lang);
			P.hits++;
			return cg;
		}
		job *j = &P.jobs[no];
		SDL_LockMutex(P.mu);
		int st = j->state;
		if (st == JOB_QUEUED) {
			// Priority 1: the CG the engine is waiting for.
			if (!reserve(j->expect)) {
				j->state = JOB_SKIPPED;
				SDL_UnlockMutex(P.mu);
				return NULL;
			}
			j->state = JOB_MAIN;
			SDL_UnlockMutex(P.mu);
			hd_decode_err err;
			cg = decode_job(j, &err);
			mark_done(j, cg != NULL);
			P.main_decodes++;
			if (!cg) {
				P.failed++;
				hd_decode_warn(no, &j->hit, P.k, &err);
				return NULL;
			}
			install(no, cg);
			cg->refcnt++;
			pack_count_hd_direct();
			pack_count_layer_hit(P.jobs[no].hit.from_lang);
			return cg;
		}
		if (st == JOB_RUNNING) {
			P.waits++;
			while (j->state == JOB_RUNNING)
				SDL_WaitCondition(P.cv, P.mu);
		}
		SDL_UnlockMutex(P.mu);
		if (st != JOB_RUNNING && st != JOB_DONE)
			return NULL;
		preload_drain();
	}
	return NULL;
}

uint64_t preload_clock(void) {
	return SDL_GetPerformanceCounter();
}

void preload_release(cgdata *cg) {
	cg->refcnt--;
	if (!cg->cached && cg->refcnt == 0)
		cgdata_free(cg);
}

void preload_relayer(void) {
	if (!P.enabled)
		return;
	SDL_LockMutex(P.mu);
	P.generation++;   // results of the old layers are discarded on drain
	SDL_UnlockMutex(P.mu);
	stop_workers();
	preload_drain();
	build_jobs();
	P.t0 = SDL_GetPerformanceCounter();
	P.last_done_ms = 0;
	start_workers();
}

void preload_note_load(uint64_t t0, bool hit) {
	double ms = elapsed_ms(t0);
	if (hit) {
		P.hit_n++;
		if (ms > P.hit_ms_max)
			P.hit_ms_max = ms;
		return;
	}
	P.load_n++;
	P.load_ms_total += ms;
	if (ms > P.load_ms_max)
		P.load_ms_max = ms;
}

static double peak_mb(void) {
#ifdef _WIN32
	PROCESS_MEMORY_COUNTERS pmc;
	if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc)))
		return (double)pmc.PeakWorkingSetSize / (1 << 20);
#endif
	return 0;
}

static bool stats_printed;

static void print_stats(void) {
	if (stats_printed)
		return;
	stats_printed = true;
	unsigned skipped = 0;
	for (int i = 0; P.enabled && i < P.njobs; i++)
		skipped += P.jobs[i].state == JOB_QUEUED || P.jobs[i].state == JOB_SKIPPED;
	printf("preload-stats: jobs=%d done=%u main_decodes=%u waits=%u hits=%u skipped_budget=%u bytes=%zu "
	       "all_done_ms=%.1f workers=%d load_n=%u load_ms_total=%.1f load_ms_max=%.2f "
	       "hit_n=%u hit_ms_max=%.3f failed=%u build_ms=%.1f peak_mb=%.0f\n",
	       P.njobs_covered, P.done, P.main_decodes, P.waits, P.hits, skipped, P.bytes,
	       P.last_done_ms, P.nthreads, P.load_n, P.load_ms_total, P.load_ms_max,
	       P.hit_n, P.hit_ms_max, P.failed, P.build_ms, peak_mb());
	fflush(stdout);
}

void preload_shutdown(void) {
	if (!P.started)
		return;
	if (P.enabled) {
		stop_workers();
		preload_drain();
	}
	if (getenv("XSYS35_PRELOAD_STATS") && !strcmp(getenv("XSYS35_PRELOAD_STATS"), "1"))
		print_stats();
	if (P.enabled) {
		for (int no = 0; no < P.njobs; no++) {
			if (P.store[no])
				cgdata_free(P.store[no]);
		}
		free(P.store);
		free(P.store_data);
		free(P.jobs);
		P.store = NULL;
		P.store_data = NULL;
		P.jobs = NULL;
		P.njobs = 0;
		msgq_free(P.done_q);
		SDL_DestroyCondition(P.cv);
		SDL_DestroyMutex(P.mu);
		P.enabled = false;
	}
	P.started = false;
}

static bool same_cg(const cgdata *a, const cgdata *b) {
	if (a->width != b->width || a->height != b->height || a->depth != b->depth ||
	    a->type != b->type || a->x != b->x || a->y != b->y || !a->alpha != !b->alpha)
		return false;
	size_t n = (size_t)a->width * a->height;
	if (memcmp(a->pic, b->pic, n * (a->depth / 8)))
		return false;
	return !a->alpha || !memcmp(a->alpha, b->alpha, n);
}

int preload_selftest(void) {
	if (P.enabled) {
		for (;;) {
			preload_drain();
			SDL_LockMutex(P.mu);
			int alive = P.alive;
			SDL_UnlockMutex(P.mu);
			if (!alive && msgq_isempty(P.done_q))
				break;
			SDL_Delay(1);
		}
		preload_drain();
	}
	print_stats();
	stats_printed = false;   // the exit hook prints the final numbers

	int checked = 0, failures = 0, skipped = 0;
	for (int no = 0; P.enabled && no < P.njobs; no++) {
		if (P.jobs[no].state == JOB_NONE)
			continue;
		bool instant;
		cgdata *cg = preload_get(no, &instant);
		if (!cg) {
			skipped++;
			continue;
		}
		bool rep;
		cgdata *fresh = hd_pack_cg(no, &rep);
		checked++;
		if (!fresh || !same_cg(cg, fresh) || !cg->cached) {
			failures++;
			printf("preload-test: MISMATCH cg %d\n", no + 1);
		}
		if (fresh)
			cgdata_free(fresh);
		cg->refcnt--;
	}
	printf("preload-test: checked=%d skipped=%d failures=%d\n", checked, skipped, failures);
	fflush(stdout);
	return failures;
}
