# ai1: the CG100 SDK made AI-first

**Status: all 7 steps done, on branch `ai1` in ~/dev/cg100-sdk-ai1 (16 commits). Nothing pushed,
published or run on a calculator.** Every add-in here has been built, simulated and (most screens)
compared with the fx-CG100 emulator. None has run on a real CG100.

AI pack: `release/cg100-sdk-ai-pack.zip`, **237,868 bytes**, 181 files (`tools/make-ai-pack.sh`).

## What exists now

| Part | Where | What it does |
|---|---|---|
| Synced base | `lib/` | Same code as cg100-addins/lib (see "lib" below) |
| Simulator | `sim.sh`, `sim/` | Runs an add-in's own C on the PC, headless; a PNG per key step + `log.txt` |
| Rule checker | `check.sh`, `tools/check.py` | Builds the .g3a, one FAIL/WARN line with a fix per broken rule, then a sim run |
| Examples | `examples/{snake,settings,notes,plot,timer,dice}` | Each with `test/keys.txt` and `test/final.png` |
| Sim test | `sim/tests/shapes` | Every gint drawing call the sim has, against a reference picture |
| AI docs | `llms-full.txt` (33 KB, one file), `AGENTS.md` (top half), `.claude/skills/cg100-app/SKILL.md`, `ADDINS.md`, `README.md` | |
| AI pack | `tools/make-ai-pack.sh`, `tools/pack/START.md` | The zip, with START.md: what to paste where, how to build |
| No-Linux route | `.github/workflows/build.yml`, `tools/check-all.sh`, `.devcontainer/` | CI checks every add-in, uploads `g3a-files` and `sim-screens` |

### 1. lib synced with ~/dev/cg100-addins/lib

Taken: exam.c/h (refuses to start in Exam Mode, says why), battery.c/h, power.c/h (`cg_power_off()`, the
OS's own off), clock.c/h (Saver/Normal/Fast; Normal, the default, never touches the clock), idle.h,
newer keys.c (CASIO's repeat: arrows only, 500/50 ms), files.c (`file_mkdir`, folders), sys.c, remote.c,
backlight.c. `hello` grew from 110,580 to 113,400 B; no warnings.

Left out or different:
- `tlb/port.py`: upstream only changed a usage line to a path in a home folder. Kept the SDK's.
- `cg.h`: two additions not upstream: a short "More headers" list (battery.h, power.h, clock.h,
  exam.h, `cg_app_name`), and on `file_list()`: **it skips files under 0x7002 bytes** (see "Found").
  Both are comments; worth taking into cg100-plus.
- `cg100.cmake`: the SDK keeps its own error message and adds `-fstack-usage` (for check.sh). It
  doesn't take upstream's `build-cg/` include dir (that's for CG100+'s build id; remote.c falls back).
- The GINT_CU code (tickless waits, cu.h) is in, but only compiles with the CG100+ gint1 toolchain;
  with the shared toolchain it is the old code, as upstream says.

### 2. Simulator (`./sim.sh <addin> --keys "..." --out dir/`)

- Builds the add-in's sources (from its CMakeLists.txt) natively with gcc, against the **real**
  `lib/text.c` and `lib/keys.c` (via upstream's `KEYS_HOST`) and `sim/sim.c`, which stands in for
  gint's drawing, sys.c, files.c and the keyboard chip. `-fsanitize=address,undefined,alignment`,
  `-fno-sanitize-recover`. No calculator toolchain needed.
- Fonts: `sim/mkhost.py` cuts lib/fonts the way fxconv does (grey pixels set widths). Images: the
  add-in's ASSETS PNGs (and names from fxconv-metadata.txt).
- Virtual clock: moves on sleep, key waits, clock reads, frames (6 ms each) and file calls (30 ms
  each). Runs are repeatable; a 2-minute timer runs in under a second.
- Key script: names from cg.h, `RIGHT:1500` (held), `RIGHTx5`, `SHIFT+7`, `wait:2000`, `gap:150`,
  `hold:50`, `#` comments in `test/keys.txt`.
- Output: `00-start.png`, `NN-KEY.png` after each step, `final.png`, `log.txt` (each screen's text
  with font, position, size, colour; images; keys; file calls; warnings).
- Catches: crashes (ASan/UBSan, with file:line, also misaligned reads), `*` in printf formats (stops),
  endless loops (5 s with no sleep/key/frame), file calls in 10 frames running, malloc beyond 6 MiB,
  text past the screen edge, characters the fonts don't have, no cg_init/cg_quit, gint's
  keyboard.h/getkey (a compile error with the fix in it), sleep_us, gint_osmenu/poweroff.
- Files go to `<out>/files/` (or `--files DIR`), with lib's 8.3 rules, even sizes, case-insensitive
  names, save files in lib's format, and `file_list()`'s 0x7002-byte filter.
- `--window`: a live SDL2 window (real time, PC keys mapped). **SDL2 headers aren't installed here**:
  compiled against headers from the Ubuntu package unpacked in /tmp, run with SDL's offscreen
  driver for 6 s (336 frames, no crash). Keyboard input in the window: not tested.

### 3. check.sh

FAILs: forbidden calls in source and in the ELF (getkey, getkey_opt, keydown*, pollevent, waitevent,
clearevents, gint_osmenu, gint_poweroff, gint_set_quit_handler), `<gint/keyboard.h>`, gint `KEY_`
names, no cg_init / cg_quit in main, `%*`/`%.*` formats, static data (.data + .data.4 + .bss +
.gint.bss from the ELF) over 306,176 B (keeps 192 KiB of gint's 512 KiB free, cgdoom-cg100's rule),
a function with over 4 KB of locals (`-fstack-usage`; the stack's depth is unknown, PLATFORM.md),
binary over 2 MiB, any compiler warning, icons not 92 x 64, a bad add-in name, a sim crash, hang,
or file calls every frame. WARNs: file calls inside a loop that draws (source heuristic), text off
screen, missing glyphs, not quitting at the end of the key script, a final screen that differs from
`test/final.png` (FAIL with `--strict`). Smoke test: `test/keys.txt`, else a few keys and BACK/AC.

Tested by: broken add-ins on purpose (keydown + KEY_EXE + keyboard.h + `%.*s` + an 8 KB local + a
per-frame file_write; a 400 KB static array; an out-of-bounds write; a misaligned uint32 read; an
endless loop): each gave its FAIL line. All examples: `check: OK`.

### 4. Examples

| Example | Shows | .g3a | Emulator comparison |
|---|---|---|---|
| snake | game loop timed with cg_ms, sprites (rgb565a sheet, dsubimage), best score via save_* | 135,244 B | title screen identical except the apple (random, timing-seeded) |
| settings | ui_menu, scrolling list with LEFT/RIGHT values, settings struct with a version, saved on change | 118,428 B | two screens identical, one after a save |
| notes | ALPHA typing (CASIO's letter keys), blinking cursor, NOTE1-9.TXT | 124,496 B | two screens identical (typing, save, reopen) |
| plot | math.h, graph/screen mapping, grid labels, pan and zoom | 135,764 B | two screens identical |
| timer | stopwatch with laps, countdown with a flashing alarm | 137,576 B | timer page identical |
| dice | written from llms-full.txt only (step 7) | 133,524 B | start screen identical |

All short and commented for a beginner; each with a key script and a reference picture.

### 5. AI docs

- `llms-full.txt`: how to answer a request, the rules (section 0), files and CMakeLists, the two
  shapes of main(), screen layout, the whole cg.h in plain words, keys and the ALPHA letter table,
  safe gint calls with signatures, images, numbers/memory/speed, common mistakes with fixes,
  building/sim/check, the full snake example, the add-in list. `tools/sync-llms.py` copies the
  example and ADDINS.md in from the files, so it can't drift (CI checks).
- `AGENTS.md`: top half is the app-making loop (describe, edit, key script, sim, LOOK at every
  PNG, check, hand over, say "simulated"); the contributor rules stay below, plus sim/llms rules.
- `.claude/skills/cg100-app/SKILL.md`: the same loop for Claude Code.
- `ADDINS.md`: CG100+, cgdoom-cg100 and the gint fork (run on CG100s), this SDK's examples
  (built and simulated only), Squish It and KhiCAS (their authors say they run under MPM; not checked
  here). The ports in ~/dev/cg100-ports are **not** listed: built, but nothing says they ran on a
  calculator. Says plainly that old fx-CG50/Prizm .g3a files and code don't run.

### 6. No-Linux route

CI now builds a template add-in, then `tools/check-all.sh` checks every add-in in the repo (root
folders, examples, sim tests), writes a table to the run summary, and uploads two artifacts:
`g3a-files` and `sim-screens` (pictures + check logs). README "No Linux?" explains Use this template
-> upload a folder in the browser -> download the artifacts. `.devcontainer/` for Codespaces.
**Not run on GitHub** (nothing pushed). The YAML parses; `check-all.sh` passes locally; the toolchain
release URL answers 200. **Sayer: "Use this template" needs the repo's Template setting switched on**
(a setting, not a file; not touched).

### 7. Newcomer test

- **README from zero**: unzipped the AI pack into a temp folder, `env -i` with a fresh HOME and
  PATH=/usr/bin:/bin: `tools/get-toolchain.sh` (51.7 MB download, SHA checked), `./new-addin.sh chess
  Chess`, `./sim.sh chess`, `./check.sh chess`, `./build.sh chess`: all worked first time, no edits.
- **From llms-full.txt only**: wrote a dice roller (1-6 dice, d4-d20, d6 pips, a shake animation,
  a saved roll count). **1 fix**: the code compiled, passed every check and looked right on the first
  run; the key script pressed BACK during the half-second roll animation, and the press was lost
  (as on the calculator: keys.c only sees keys that are down when it scans). Docs were missing that;
  added to llms-full.txt (common mistakes, and the sim section: add `wait:` after slow keys) and the
  skill. Honest limit: I wrote the SDK, so I'm not a real newcomer. A fresh agent or person given only
  llms-full.txt is the real test.

## Found along the way

- **`file_list()` can't list small files.** It keeps MPM's add-in filter: files under 0x7002 bytes are
  left out. Found when notes' list stayed empty in the emulator but not in the sim. Now in cg.h,
  llms-full.txt, and the sim does the same. Upstream cg.h doesn't say it.
- **p8 images crash in the emulator** (illegal instruction in gint's p8 drawer: SH-DSP `ldrs` repeat
  loops). The CG100 has the DSP (CGDoom uses repeat loops), so this is an emulator gap, but the docs
  recommend `rgb565a` (checked in the emulator) and say p8 wasn't checked.
- The calculator's GCC 16 makes implicit declarations an error (plot used `abs()` without stdlib.h);
  the sim now does too.
- The sim's lines, circles, ellipses, polygons and border rectangles now step exactly as gint's do;
  `sim/tests/shapes` matches the emulator pixel for pixel.

## How the sim was checked against "the calculator"

Locally only, with the fx-CG100 emulator (~/dev/cg100/casio-emu/casio-cg50, `cgemu`, real OS 02.20 and
real gint/fxlibc from Sayer's flash dump): built each .g3a, ran the same keys, compared the 396 x 224
panel in RGB565. 10 screens across hello, settings, notes, plot, timer, dice and shapes are
identical; snake's title screen differs only in its random apple. The emulator, its dump and these comparisons aren't
in the SDK; they are a cross-check, not a calculator test.

## Sim vs calculator: what differs

- Speed: virtual time; frames cost a nominal 6 ms, file calls 30 ms. Real draw and maths speed
  (soft-float double, big redraws) are not modelled.
- The OS: files are a folder on the PC; no Fugue quirks beyond even sizes, 8.3 names and
  file_list's filter. No USB link, no power-off, battery always 3 bars, Exam Mode never on.
- gint's own 8x9 font (dtext without dfont) is drawn with font_mono; the docs say to use text().
- Images: drawn from the PNG in full colour; fxconv's p8/p4 palette reduction isn't modelled.
- Byte order: the PC is little-endian, the calculator big-endian; save files made in the sim carry
  the add-in's data in PC order.
- Stack: only checked statically (4 KB per function); the sim runs on the PC's big stack.
- rand() differs between glibc and fxlibc (the examples use their own generator).

## Left to do

- Run the examples on a real CG100 (snake's sprites, notes' files, settings' save are the
  interesting ones; p8 images too). Until then everything here is "simulated".
- Push `ai1`, switch on the Template setting, and watch the first CI run (artifacts, summary).
- Take the two cg.h comments (file_list's filter, the header list) into cg100-plus.
- `--window` with real keyboard input on a machine with SDL2 (`apt install libsdl2-dev`).
- sim.sh on macOS: not tried (`-Wl,--wrap` and `malloc_usable_size` are Linux-only as written).
- A true newcomer test: someone (or a fresh agent) with only llms-full.txt.
