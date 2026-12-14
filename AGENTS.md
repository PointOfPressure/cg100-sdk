# AGENTS.md

For coding agents and for people. CLAUDE.md points here. The first part is for making an add-in;
the second for changing the SDK itself.

# Making an add-in

Someone describes an app ("a snake game", "a unit converter"); you write it, run it in the
simulator, look at it, check it, and hand over a `.g3a` for their fx-CG100 / Graph Math+.

**Read first:** `llms-full.txt`. It has the rules (section 0: break one and the calculator freezes),
the whole API, the keys, the limits, common mistakes and a full example. `lib/cg.h` is the API's
source; `examples/` has six small add-ins to copy from.

## The loop

1. **Describe:** pin down what the app does, its screens and its keys. BACK quits. Keep it small.
2. **Make or edit:** `./new-addin.sh myapp MyApp` (folder, name of 1-8 letters/digits), then write
   `myapp/src/main.c`. Start from the closest example (`examples/snake` for a game, `settings` for
   menus and options, `notes` for typing, `plot` for maths, `timer` for clocks).
3. **Key script:** write `myapp/test/keys.txt`: the keys a person would press to try every screen,
   ending with the keys that quit (word list in `sim.sh`'s header and llms-full.txt section 10).
4. **Simulate:** `./sim.sh myapp`. It builds the add-in for the PC with AddressSanitizer and UBSan,
   plays the keys against a virtual clock, and writes `myapp/sim-out/NN-KEY.png` after each step,
   `final.png`, and `log.txt` (every text and image on each screen, file calls, warnings).
5. **Look:** open the PNGs, every one, not only log.txt. Check: is the text inside the screen and
   not overlapping, does each key do what it should, is anything missing, would a person
   understand the screen? Fix and go back to 4.
6. **Check:** `./check.sh myapp`. It builds `myapp/MyApp.g3a` and fails with a fix-it line for each
   platform rule broken, then runs the sim under the sanitizers. Fix every FAIL; read every WARN.
   When the screens are right: `cp myapp/build-sim/check/final.png myapp/test/final.png`.
7. **Hand over:** the `.g3a` path and how to install it (USB flash drive mode, copy it, eject;
   then the add-in menu). Say plainly that it was built and simulated, not run on a calculator.

No toolchain yet: `tools/get-toolchain.sh` (Linux x86_64; Windows: WSL; it goes to
`~/.local/share/cg100-toolchain`, and anywhere else needs `export CG100_TOOLCHAIN=<folder>` in every shell;
`check.sh` says where it looked). `./sim.sh` needs only gcc
and Python 3 with Pillow. No Linux at all: the GitHub template route in README.md ("No Linux?").

Claude Code: the `cg100-app` skill (`.claude/skills/cg100-app/SKILL.md`) runs this loop.

# Changing the SDK

## What this is

The add-in SDK for a jailbroken CASIO fx-CG100 / Graph Math+: `lib/` (the base every add-in is built on,
shared with [CG100+](https://github.com/PointOfPressure/cg100-plus)), `hello/` (the template), `new-addin.sh`,
`build.sh`. Add-ins run under MPM, installed by [Casio Unlocked](https://github.com/PointOfPressure/casio-unlocked).

## Set up and build

    tools/get-toolchain.sh          # prebuilt toolchain, Linux x86_64, ~55 MB, SHA-256 checked
    ./build.sh hello                # -> hello/Hello.g3a
    ./new-addin.sh chess Chess      # new add-in from hello/

Host packages: cmake, make, python3 with Pillow, libpng (Ubuntu: `cmake make python3-pil libpng16-16t64`).
Not on Linux x86_64: build the toolchain with cgdoom-cg100's `tools/build-toolchain.sh` and set `CG100_TOOLCHAIN`.
CI (`.github/workflows/build.yml`) does exactly this on every push and PR.

## Done means

1. `./check.sh` passes for `hello`, a fresh `./new-addin.sh` add-in, every `examples/*` and `sim/tests/shapes`
   (with `--strict`), with no new warnings (`-Wall -Wextra`).
2. The `.g3a` is under 2 MiB.
3. Every public function in `lib/` is declared and explained in `lib/cg.h`. cg.h is the manual: if you add, change
   or remove an API, cg.h and the README's "What the base gives you" change in the same commit.
4. The PR says plainly what was run on a real calculator and what was not (template in `.github/`). Building is not
   testing. Never write "works" for something only compiled.

## Rules of the platform (break one and the calculator freezes or resets)

- Old fx-CG50 `.g3a` files and stock gint don't run. Only the CG100 gint fork (in the toolchain) does.
- Quit by returning from `main()`, after `cg_quit()`. Never `gint_osmenu()`, `gint_poweroff()`,
  `gint_set_quit_handler()`, gint's `getkey()` / `keydown()` or gint's key names: use the base's keys (cg.h).
- Start with `if(!cg_init()) return 1;`. It sets up code-page protection; without it file calls crash.
- Static data shares 512 KiB with gint: big arrays go on the heap (`malloc`, about 6 MiB).
- File calls hand control to the OS: never per frame, and redraw the whole screen after one.
- 16/32-bit reads from odd addresses are an address error. Use memcpy for unaligned data.
- printf on the calculator (fxlibc) has no `*` width or precision: `"%.*s"` reads garbage. Cut strings with memcpy.
  `%ld %zu %.4g` are fine. The C library is fxlibc's, a small one (no `bsearch`, `strlcpy`, `M_PI`):
  the sim fails on any call it lacks (`sim/calc-libc.txt`, made by `tools/mk-calc-libc.sh`).
- Screen 396 x 224, RGB565 (`C_RGB(r,g,b)`, 0-31 each). File names 8.3. Binary at most 2 MiB.
- Hardware, memory map and OS details: cgdoom-cg100's
  [PLATFORM.md](https://github.com/cheparukhin/cgdoom-cg100/blob/main/docs/PLATFORM.md) and
  [DEVELOPMENT.md](https://github.com/cheparukhin/cgdoom-cg100/blob/main/docs/DEVELOPMENT.md). Read them before
  touching `lib/sys.c`, `lib/tlb/` or anything that talks to the OS.

## Rules for agents

- Never flash, write to or send anything to a connected calculator (fxlink, USB copy, OS update) unless the person
  you work for says so for that step.
- Never commit build output (`.g3a`, `build-cg/`, `build-sim/`, `sim-out/`), CASIO OS images, OS fonts, or
  calculator screenshots. The simulator's pictures of our own examples (`test/final.png`) are fine.
- The simulator (`sim/`) follows gint's drawing exactly where it can (lines, circles, text are pixel-for-pixel):
  a change to it is checked against `sim/tests/shapes/test/final.png` and the examples (`./check.sh <x> --strict`).
- `llms-full.txt` must stay true: an API change updates it too; `tools/sync-llms.py` refreshes its example.
- `lib/` is the same code as `cg100-plus/lib/`. A change here that CG100+ needs is made in both, or flagged in the PR.
- `lib/tlb/` is GPL-2.0 (from CGDoom). Don't copy code from it into LGPL files, or the other way.
- Keep to the code's style: C, gnu11, 4 spaces, `if(` with no space, short comments that say why.
  No new dependencies or generated files without a reason in the PR.
- Text on screen follows CASIO's OS: short, plain words, the same names for keys (EXE, AC, BACK, SHIFT).
- Credit other people's code by name and licence, in the file and in NOTICE.md.
- Unsure whether something is safe on a calculator? Ask in the PR rather than guess.

## Where to ask

Issues here, the [Casio Unlocked Discord](https://discord.gg/RHapgDBtj7) (#dev), or the
[Planète Casio thread](https://www.planet-casio.com/Fr/forums/topic19785-1-casio-unlocked-jailbreak-de-la-fx-cg100-graph-math-windows-et-linux.html).
