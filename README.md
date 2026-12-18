# CG100 SDK

Write your own add-ins for a jailbroken fx-CG100 / Graph Math+.

This is the base [CG100+](https://github.com/PointOfPressure/cg100-plus) is built on: keys, fonts with maths symbols,
menus, files and saves, and the code-page protection that stops add-ins crashing on the CG100. It sits on top of
[gint](https://git.planet-casio.com/Lephenixnoir/gint) and the [fxSDK](https://git.planet-casio.com/Lephenixnoir/fxsdk)
by Lephenixnoir, using the CG100 gint fork from [cgdoom-cg100](https://github.com/cheparukhin/cgdoom-cg100).

Add-ins need a calculator jailbroken with [Casio Unlocked](https://casio-unlocked.pages.dev) (its own add-in loader, not MPM).
Help and questions: the [Casio Unlocked Discord](https://discord.gg/RHapgDBtj7) or the
[Planète Casio thread](https://www.planet-casio.com/Fr/forums/topic19785-1-casio-unlocked-jailbreak-de-la-fx-cg100-graph-math-windows-et-linux.html).

## With an AI

You don't need to know C. Two ways:

- **Claude Code** (or another coding agent) in this folder: say what you want ("make me a snake
  game"). It follows [AGENTS.md](AGENTS.md) and the `cg100-app` skill: writes the add-in, runs it in
  the simulator, looks at the screens, runs `check.sh`, and gives you the `.g3a`.
- **A chat AI** (Claude, ChatGPT ...): paste [llms-full.txt](llms-full.txt) (everything it needs, in one
  file), then describe your app. Put the files it gives you in a folder here and run `./check.sh`,
  or use GitHub (below). The ready-made zip: `tools/make-ai-pack.sh` -> `release/cg100-sdk-ai-pack.zip`.

Either way the add-in has only been built and simulated until it runs on your calculator.

## What's here

    lib/            the base (lib/cg.h is the manual)
    hello/          the smallest add-in: a square you move with the arrows (the template)
    examples/       snake, settings, notes, plot, timer, dice: small add-ins to copy from
    new-addin.sh    copy hello/ into a new add-in
    sim.sh          run an add-in on the PC and get pictures of its screens
    check.sh        build the .g3a and check it against the calculator's rules
    build.sh        just build the .g3a
    llms-full.txt   everything an AI (or a person) needs, in one file
    ADDINS.md       other open-source CG100 add-ins to learn from
    tools/          get-toolchain.sh, mkfont.py, check-all.sh, make-ai-pack.sh
    AGENTS.md       how to make an add-in with an agent; rules for changing this repo

## 1. Toolchain (once)

You need the SH cross compiler, the fxSDK and the CG100 gint fork. Stock gint won't do: it has no OS 02.20 table.

On Linux x86_64 (Windows: in WSL), get the prebuilt one (about 55 MB, SHA-256 checked; sources listed in its release):

    tools/get-toolchain.sh          # -> ~/.local/share/cg100-toolchain

It needs cmake, make, Python 3 with Pillow and libpng (Ubuntu: `sudo apt install cmake make gcc python3-pil
libpng16-16t64`). Anywhere else, build it (macOS too):

    git clone https://github.com/cheparukhin/cgdoom-cg100 ~/cgdoom-cg100
    cd ~/cgdoom-cg100
    tools/build-toolchain.sh

That takes a while (it builds GCC). Its docs/DEVELOPMENT.md lists the pinned commits.

If your toolchain is somewhere else: `export CG100_TOOLCHAIN=/path/to/toolchain`.

## 2. Make, try and build an add-in

    ./new-addin.sh chess Chess      # folder, name (1-8 letters/digits)
    ./sim.sh chess                  # run it on the PC: pictures in chess/sim-out/
    ./check.sh chess                # build chess/Chess.g3a and check the rules

Your code goes in `chess/src/main.c`. Icons are `chess/assets/icon-uns.png` and `icon-sel.png` (92 x 64).

**The simulator** (`sim.sh`) builds the add-in's own C for the PC (gcc and Python with Pillow; no calculator
toolchain needed) and plays keys against a virtual clock: `./sim.sh chess --keys "EXE RIGHT RIGHT wait:1000 BACK"`.
After each key it saves the screen as a PNG (396 x 224, the calculator's own fonts and colours), and `log.txt`
lists the text and images on each screen, the file calls and any warnings. It runs with AddressSanitizer and
UBSan, so an overflow or an odd-address read stops it with the file and line, where the calculator would crash.
`chess/test/keys.txt` holds the add-in's own key script. `--window` opens a live window if SDL2 is installed
(arrows, Enter = EXE, Esc = BACK, Backspace = DEL, digits). Its screens match gint's drawing pixel for pixel
(checked against an fx-CG100 emulator), but it is not the calculator: speed, the OS and the hardware differ.

**check.sh** builds the `.g3a` and fails, with a line saying how to fix it, on: gint's getkey/keydown or key
names, gint_osmenu/poweroff/quit handler, no cg_init/cg_quit, `"%.*s"` formats, static data over budget,
big locals on the stack, a binary over 2 MiB, compiler warnings, icons not 92 x 64, a crash or hang in the
simulator, file calls every frame. Then it runs the simulator's smoke test.

## 3. Put it on the calculator

Plug the calculator in, pick USB flash drive mode, copy the `.g3a` to the drive and eject it.
Then HOME, TOOLS, pick the add-in, EXE.

## No Linux?

The repository builds itself on GitHub:

1. On GitHub, **Use this template** (or fork it) to get your own copy.
2. Add your add-in's folder in the browser (Add file > Upload files: `myapp/CMakeLists.txt`, `myapp/src/main.c`,
   `myapp/assets/icon-*.png`, `myapp/test/keys.txt`), or edit one there, and commit.
3. The **Actions** tab shows the build. When it ends, download **g3a-files** (every add-in's `.g3a`) and
   **sim-screens** (the simulator's pictures and the check logs) from the run's Artifacts. The run's summary
   lists each add-in with OK or FAIL; a FAIL's reasons are in its log in sim-screens.

GitHub Codespaces opens it with everything installed (`.devcontainer/`), terminal and all.

## What the base gives you (lib/cg.h)

- `cg_init()` / `cg_quit()`: calculator check, code-page protection, a millisecond clock.
  `cg_init()` says no (and the add-in quits) in CASIO's Exam Mode.
- Keys: `keys_update()` once a frame, then `key_down`, `key_pressed`, `key_released`, `key_repeat`;
  `key_wait()` for menus. Only the four arrows auto-repeat, as in CASIO's OS.
- Text: `font_s`, `font_m`, `font_l`, `font_mono` with Greek and maths symbols;
  `text`, `text_center`, `text_right`, `text_wrap`.
- Screens: `ui_frame`, `ui_hint`, `ui_menu`, `ui_message`, `ui_confirm`.
- Files: `file_read`, `file_write`, `file_size`, `file_delete`, `file_mkdir`; `save_read` / `save_write`
  with a checksum.
- Extras in their own headers: `battery.h` (battery level), `power.h` (switch off the OS's way),
  `clock.h` (CPU clock modes).
- Images: put a PNG in the add-in's `assets/`, list it under `ASSETS` in `CMakeLists.txt`,
  declare `extern bopti_image_t img_<name>;`, draw with `dimage` / `dsubimage` (gint). 1-bit transparency.
- Emergency exit from any add-in: hold SHIFT + 7 + 3 + AC for 2 s.
- Safe start: hold DEL while launching.

## Rules that differ from fx-CG50 guides

- Old fx-CG50 `.g3a` files don't run. Only add-ins built with the CG100 gint fork do.
- Quit by returning from `main()`. Never `gint_osmenu()`, `gint_poweroff()`, `gint_set_quit_handler()`,
  and never gint's `getkey()` / `keydown()`: use the base's keys.
- Screen 396 x 224, colours RGB565: `C_RGB(r, g, b)`, each 0-31.
- Keep big arrays out of globals: static data shares 512 KiB with gint. `malloc` them (about 6 MiB free).
- File calls hand control to the OS: never per frame. Redraw the whole screen afterwards.
- 16/32-bit reads from odd addresses crash (address error).
- Binary limit 2 MiB. File names 8.3.

## Licence

LGPL-3.0-or-later, except `lib/tlb/` (GPL-2.0, from CGDoom). Details in [NOTICE.md](NOTICE.md).
Not affiliated with or endorsed by CASIO.
