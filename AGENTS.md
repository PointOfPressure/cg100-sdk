# AGENTS.md

Read this before changing anything here. It is for coding agents and for people; CLAUDE.md points here.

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

1. `./build.sh hello` and a fresh `./new-addin.sh` add-in both build, with no new warnings (`-Wall -Wextra`).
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
- Screen 396 x 224, RGB565 (`C_RGB(r,g,b)`, 0-31 each). File names 8.3. Binary at most 2 MiB.
- Hardware, memory map and OS details: cgdoom-cg100's
  [PLATFORM.md](https://github.com/cheparukhin/cgdoom-cg100/blob/main/docs/PLATFORM.md) and
  [DEVELOPMENT.md](https://github.com/cheparukhin/cgdoom-cg100/blob/main/docs/DEVELOPMENT.md). Read them before
  touching `lib/sys.c`, `lib/tlb/` or anything that talks to the OS.

## Rules for agents

- Never flash, write to or send anything to a connected calculator (fxlink, USB copy, OS update) unless the person
  you work for says so for that step.
- Never commit build output (`.g3a`, `build-cg/`), CASIO OS images, OS fonts, or calculator screenshots.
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
