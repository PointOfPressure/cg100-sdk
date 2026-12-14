---
name: cg100-app
description: Make or change an add-in (.g3a app or game) for a jailbroken CASIO fx-CG100 / Graph Math+ with this SDK. Use when someone asks for a calculator app, game or tool ("make me a snake game", "a unit converter for my calculator"), or to fix or change an add-in in this repository. Writes the C, runs it in the simulator, looks at the screens, runs check.sh and hands over the .g3a.
---

# Make a CG100 add-in

You write the add-in, see it in the simulator, check it, and hand over a `.g3a`. The person may
know no C: decide the details yourself, ask only about what the app should do.

## 0. Before writing code

- Read `llms-full.txt` sections 0 (rules), 2 (shapes of main), 4-6 (API, keys, drawing) and 9
  (common mistakes). It is the contract: use only what it lists.
- Pick the closest example and read its `src/main.c`: `examples/snake` (game loop, sprites, saved
  score), `examples/settings` (menus, option list, saved settings), `examples/notes` (typing with
  ALPHA, files), `examples/plot` (maths, pan/zoom), `examples/timer` (clocks, live screen).
- Settle in a sentence or two: the screens, the keys on each (BACK always goes back / quits), what
  is saved. Tell the person in plain words if they gave no details.

## 1. Make it

```sh
./new-addin.sh <folder> <Name>        # Name: 1-8 letters/digits; it becomes <Name>.g3a
```

Write `<folder>/src/main.c` (one file is fine up to ~600 lines). Images: PNGs in `assets/`, listed
under `ASSETS` in `CMakeLists.txt`, with `assets/fxconv-metadata.txt` (llms-full.txt section 7).
Write `<folder>/test/keys.txt`: the keys that visit every screen and feature, ending with the keys
that quit. `#` comments say what each line shows. After a key that starts something slow (an
animation), add `wait:600`: a key pressed while the add-in is busy is lost, on the calculator too.
To type text use `type:CuSO4.5H2O` (one key per character; letter-to-key table in llms-full.txt
section 10). The C library is fxlibc's, not a PC's: the sim stops on a call or a printf format it
lacks (list in llms-full.txt section 8).

## 2. Run it and LOOK

```sh
./sim.sh <folder>                     # or --keys "EXE RIGHT wait:500 BACK" for a quick try
```

Then open every `<folder>/sim-out/*.png` with the Read tool and look at it as the person would:

- Is everything on the screen (nothing cut at the right or bottom), nothing overlapping, text
  readable on its background, the layout tidy (aligned, even spacing)?
- Does each key in the script do what it should? Compare consecutive pictures.
- Does the screen say what keys do (ui_hint) in CASIO's words (EXE, BACK, AC, DEL, OK)?

`sim-out/log.txt` lists each screen's text and images with positions: use it for exact numbers,
not instead of looking. Fix, run again, look again. A crash prints the file and line: fix the
cause, don't hide it.

## 3. Check and build

```sh
./check.sh <folder>
```

Fix every `FAIL` (each has a `fix:` line) and think about every `WARN`. Repeat until
`check: OK`. If the toolchain is missing, run `tools/get-toolchain.sh` (Linux x86_64) first (it installs to
`~/.local/share/cg100-toolchain`; elsewhere, `export CG100_TOOLCHAIN=<folder>` in every shell).
When the screens are right, keep the last one as the reference:
`cp <folder>/build-sim/check/final.png <folder>/test/final.png`. Why: from then on `check.sh`
compares each run's last screen with it and WARNs when it changed, so a later edit that breaks
a screen is caught. After a change you meant, look at the new screen and copy it again.

## 4. Hand over

- The `.g3a`: `<folder>/<Name>.g3a`, its size, and how to install it: USB cable, USB flash drive
  mode, copy the file to the drive, eject; then open it from the add-in menu (MPM).
- One or two of the screens (paths to the PNGs), what each key does.
- Say plainly: built and simulated, **not run on a calculator**. Never write that it works on the
  calculator unless someone ran it there.
- Never copy anything to a connected calculator yourself, and never push or publish unless asked.

## Rules that are easy to break (all in llms-full.txt section 0)

- `if(!cg_init()) return 1;` first, `cg_quit(); return 0;` last. No getkey/keydown/gint_osmenu.
- `keys_update()` once per frame; `dupdate()` to show anything; `cg_sleep_ms()` in frame loops.
- No `%.*s` / `%*d`. No big arrays on the stack or as globals: `malloc`.
- File calls once at start and on change, never every frame. Names 8.3.
- Only characters the fonts have (ASCII, Latin-1, Greek, arrows, maths symbols).
