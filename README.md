# xsytem35-sdl2

This is a multi-platform port of `xsystem35`, a free implementation of
AliceSoft's System 3.x game engine.

## About this fork (branch `hd`)

This branch adds HD rendering, overlay packs and test hooks on top of
upstream [kichikuou/xsystem35-sdl2](https://github.com/kichikuou/xsystem35-sdl2).
`master` is kept identical to upstream. All changes are on `hd`. Without the
new options or files, the engine behaves exactly like upstream.

### HD rendering (`-hdscale K`)

The game logic still runs at 640x480. The engine renders internally at K
times that size (K = 1-4) and converts coordinates at the script boundary. That
covers CG placement, commands, Gpx, text frames, effects and the window sizes
stored in save files. Saves stay in logical units, so they are compatible
between scales and with upstream.

- **HD images:** a true-color CG is replaced by an HD image of exactly K times
  its size if there is one. The engine looks for it in an overlay pack (below)
  or in the `-hddir` folder (`CGnnnn.webp` or `.qnt`, 1-based numbers).
- **Fallback:** without an HD image, the original is enlarged with
  nearest-neighbour sampling.
- **8-bit CGs:** palette images and alpha maps are never replaced, only
  enlarged.

| Option | Profile key (`.xsys35rc`) | Default |
|---|---|---|
| `-hdscale K` | `hd_scale: K` | 1 |
| `-hddir DIR` | `hd_dir: DIR` | `hd` |

### Overlay packs (`.xpk`)

Packs replace or add resources without modifying the original `.ALD` archives.
Every resource type can come from a pack: scenario (SCO), CG, wave, BGM and
data. The engine opens every `*.xpk` in the pack directory, in byte order of
the file names, and keeps them memory-mapped for the whole run. Lookups go
through `ald_getdata`, so pack entries are zero-copy. `lnkIsLink` and
`lnkIsData` also see resources that exist only in a pack.

| Option | Profile key | Default |
|---|---|---|
| `-packdir DIR` | `pack_dir: DIR` | `pack` |
| `-lang TAG` | `language: TAG` | `ja` (no language layer) |

There are two kinds of pack:

- **Common pack:** for example, the HD images at one scale.
- **Language pack:** tagged with a language such as `ko`, for example images
  whose text has been re-lettered. Only packs of the active language are used.

Lookup order is: language packs of the active language, then common packs,
then the original `.ALD`.

For CGs, the first layer that holds the number decides. Within it, the entry
at scale K is used if there is one, otherwise the scale-1 entry is enlarged.
If the language layer has a CG, a common-layer HD image of that CG is never
used. Such an image would still show the original text.

Each CG entry stores the size, offset and type of the original CG. So an HD
entry is decoded directly, and the original image is never decoded. WebP
entries are decoded straight into the CG buffer. The `case ALCG_WEBP` that the
CG loader lacked has been added.

#### File format (version 1, little endian)

```
header (128 bytes)
  +0  "XPK1"   +4 u16 version=1   +6 u16 header_size=128
  +8  u8 kind (1 common, 2 language)   +9 u8 scale (0 = mixed)
  +12 char[8] language tag   +20 u32 entry_count
  +24 u64 index_off   +32 u32 index_size (= entry_count * 40)
  +36 u32 text_size   +40 u64 text_off      (reserved, 0)
  +48 u64 name_off    +56 u32 name_size     (UTF-8 display name of the language)
  +60 u32 flags   +64 u64 build_time   +72 char[16] build_tool
payloads, each 16-byte aligned, stored as-is (WebP / QNT / OGG / WAV / SCO ...)
index: 40-byte records sorted by (type, no, scale)
  u8 type (DRIFILETYPE)  u8 scale  u16 flags (1 alpha, 2 meta valid)
  u32 no (0-based)  u64 offset  u32 size  u32 crc32
  u16 w  u16 h  i16 x  i16 y  u8 cg type  u8 depth   (meta of the original CG)
  u16 + u32 reserved
```

The engine checks each entry's CRC32 the first time the entry is used. If the
CRC is wrong, the entry is treated as absent. A pack with a bad header is
skipped with a warning.

### Translation tables and in-game language switching

A language pack can also contain a text section (`TXT1`). The engine then
replaces text **at display time**. The scenario, variables and save files stay
in the original language. So saves are compatible between languages and with
the original game, and string comparisons in scripts are unaffected.

There are two kinds of entries:

- **Messages:** System 3.9 stores message text in `System39.ain`, and the
  scenario refers to it by index (opcode `2F 7C`). Translations are keyed by
  that index.
  - The table records the CRC32 and message count of the `.ain` it was built
    for. A table built for a different `.ain` is ignored, with a warning.
  - Line breaks in such games are usually script calls, so a translation must
    keep the line structure of the original block.
- **Strings:** any other text that reaches the message window or a selection is
  looked up by its original bytes. This covers names and other strings printed
  from string variables. Full-width padding (as added by `MP`) is kept.

The display path (message window, selections, texthook) works in UTF-8 whatever
the scenario encoding is. Untranslated Shift_JIS text is converted once.

The active language is decided at startup, in this order:

1. `-lang TAG`
2. `<savedir>/language.txt`
3. the profile key `language`
4. `ja`

On Windows, the menu bar has a **Language / 言語** submenu. Switching
reloads the text table, clears the CG cache, applies the language's fonts and
remembers the choice in `language.txt`. Text already on screen is not redrawn.

Fonts per language: `ttfont_mincho.<tag>`, `ttfont_gothic.<tag>` and the
`_face` variants override the plain keys for that language. For example:

```
language: ko
ttfont_mincho.ko: KoPubWorldBatang-Medium.ttf
```

#### Text section format (version 1, little endian)

All offsets are relative to the start of the text section.

```
+0  "TXT1"  +4 u32 version=1  +8 u32 ain_msg_count  +12 u32 ain_crc32
+16 u32 msg_count  +20 u32 str_count  +24 u64 msg_index_off  +32 u64 str_index_off
+40 u64 blob_off   +48 u32 blob_size  +52 u32 reserved
msg index: msg_count x {u32 off, u32 len}      off = 0xFFFFFFFF: no translation
str index: str_count x {u64 fnv1a64(original), u32 orig_off, u32 orig_len, u32 off, u32 len}
           sorted by hash, then by original bytes
texts: UTF-8, no NUL; originals: raw bytes as the engine sees them (e.g. Shift_JIS)
```

### Test hooks

These options are for automated, headless comparison runs. Set
`SDL_VIDEODRIVER=offscreen` and `SDL_AUDIODRIVER=dummy` to run headless.

| Option | Effect |
|---|---|
| `-test-screenshot ms:path` | Save a BMP of the screen `ms` milliseconds after start |
| `-test-exit ms` | Quit after `ms` milliseconds |
| `-test-shot-on-wait n:path` | Save a BMP at the n-th input wait |
| `-test-exit-on-wait n` | Quit at the n-th input wait |
| `-test-notext` | Do not draw any string |
| `-test-pack-lookup no:scale` | Print which pack serves CG `no` (0-based), then exit |
| `-test-switch-lang-on-wait n:tag` | Switch the language at the n-th input wait |
| `-test-click-on-wait n:x:y[:period]` | Left-click at (x, y) at the n-th input wait, and every `period` waits after it |
| `-test-save-on-wait n:slot` | Save to a slot at the n-th input wait |
| `-test-load-save n:slot` | Load a slot (1-based) at the n-th input wait |

If the environment variable `XSYS35_PACK_STATS=1` is set, the engine prints
pack statistics at exit. They include lookups, language and common hits,
direct HD decodes, decodes of original CGs, CRC failures, and translated or original messages and strings (`msg_tl`, `msg_orig`, `str_tl`).

The unit tests `hd_test` and `pack_test` run with `ctest`.

## Compatibility

See the [game compatibility table](game_compatibility.md) for a list of games
that can be played with xsystem35-sdl2.

## Unique Features

In addition to the original System 3.x functionalities, xsystem35-sdl2 offers
the following features:

### Playing Audio Files as Virtual CD Music

Many System 3.x games feature music as audio tracks on the CD-ROM. xsystem35
can play music from audio files, eliminating the need to insert CDs. Supported
audio file formats are MP3 and Ogg. To use ripped audio files, create a file
named `playlist.txt` in the game directory and list the paths to your tracks,
one per line. For example:

```
# The first line is not used
BGM/track02.mp3
BGM/track03.mp3
...
```

The first line is not used because the first track on a game CD is typically a
data track.

Some games have integrated music as MIDI. In such cases, the music won't play
using the virtual CD feature. If you encounter a `Cannot load MIDI` error
message, you might need to set the `SDL_SOUNDFONTS` environment variable to
point to an `.sf2` file. For example:

```
SDL_SOUNDFONTS=/usr/share/soundfonts/GeneralUser.sf2 xsystem35
```

### Unicode Translation Support

While the original System 3.x only supported Shift_JIS (a Japanese character
encoding), xsystem35 supports Unicode and can run games translated into
languages other than Japanese and English.

For instructions on how to build a game with Unicode support, see the
[xsys35c](https://github.com/kichikuou/xsys35c) documentation.

### Debugging

xsystem35 features a built-in debugger that allows you to step through the game
and examine or modify game variables. There are two ways to use the debugger:

- Through [Visual Studio Code](https://code.visualstudio.com/) (recommended):
  The [vscode-system3x](https://github.com/kichikuou/vscode-system3x) extension
  provides a graphical debugging interface for System 3.x.
- Using the CLI Debugger: Running xsystem35 with the `-debug` option will
  launch the debugger with a console interface. Type `help` to see a list of
  available commands.

### Streamer Mode

xsystem35 introduces a "Streamer Mode" to make playing games with NSFW content
safer for streaming or public viewing. When enabled with the `-censor <file>`
option, images specified in the provided file will be automatically mosaiced.

The `misc/censor/` directory contains example censor list files for some games.

## Installation

Prebuilt packages for Windows and Android can be downloaded from the
[Releases](https://github.com/kichikuou/xsystem35-sdl2/releases) page.

For other platforms, refer to the [Building](#building) section.

## Running
### Windows

Copy `xsystem35.exe` to the game folder and run it.

### Android

See [android/README.md](android/README.md#usage).

### Other Platforms

Run xsystem35 from within the game directory.

```bash
$ cd /path/to/game_directory
$ xsystem35
```

See [xsystem35 command manual](doc/xsystem35.6.adoc) for detailed usage.

## Building

SDL2 is used by default. To build with SDL3 (3.4 or later) and SDL3_mixer (3.2
or later), pass `-DXSYSTEM35_SDL_VERSION=3` to `cmake`. Android always uses
SDL3.

### Linux (Debian / Ubuntu)

```bash
$ sudo apt install build-essential cmake libsdl2-dev libsdl2-mixer-dev libfreetype-dev libwebp-dev libportmidi-dev libcjson-dev asciidoctor
$ mkdir -p out/debug
$ cd out/debug
$ cmake -DCMAKE_BUILD_TYPE=Debug ../../
$ make && make install
```

For SDL3, install `libsdl3-dev libsdl3-mixer-dev` instead of
`libsdl2-dev libsdl2-mixer-dev`. If your distribution does not package
SDL3_mixer, add `-DXSYSTEM35_FETCH_SDL3_MIXER=ON` to download and build it from
source. Install `libfluidsynth-dev` before this to enable MIDI playback through
FluidSynth.

```bash
$ cmake -DCMAKE_BUILD_TYPE=Debug -DXSYSTEM35_SDL_VERSION=3 -DXSYSTEM35_FETCH_SDL3_MIXER=ON ../../
```

### MacOS

[Homebrew](https://brew.sh/) is required.

```bash
$ brew install cmake pkg-config sdl2 sdl2_mixer freetype webp portmidi cjson asciidoctor
$ mkdir -p out/debug
$ cd out/debug
$ cmake -DCMAKE_BUILD_TYPE=Debug ../../
$ make && make install
```

For SDL3, install `sdl3 sdl3_mixer` instead of `sdl2 sdl2_mixer`.

### Windows

[MSYS2](https://www.msys2.org) is required.

```bash
$ pacman -S cmake mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-SDL2 mingw-w64-ucrt-x86_64-freetype mingw-w64-ucrt-x86_64-SDL2_mixer mingw-w64-ucrt-x86_64-libwebp mingw-w64-ucrt-x86_64-portmidi mingw-w64-ucrt-x86_64-cjson
$ mkdir -p out/debug
$ cd out/debug
$ cmake -G"MSYS Makefiles" -DCMAKE_BUILD_TYPE=Debug ../../
$ make
```

For SDL3, install `mingw-w64-ucrt-x86_64-sdl3 mingw-w64-ucrt-x86_64-sdl3-mixer`
instead of `mingw-w64-ucrt-x86_64-SDL2 mingw-w64-ucrt-x86_64-SDL2_mixer`.

### Emscripten

```bash
$ mkdir -p out/wasm
$ cd out/wasm
$ emcmake cmake -DCMAKE_BUILD_TYPE=MinSizeRel ../../
$ make
```

To use the generated binary, check out
[Kichikuou on Web](https://github.com/kichikuou/web) and copy `out/xsystem35.*`
into its `docs` directory.

### Android

See [android/README.md](android/).
