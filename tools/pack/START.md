# Start here: CG100 add-ins with an AI

Unzip, then `cd cg100-sdk-ai-pack` (the zip's one folder). Every command below runs from inside it.

This zip is the CG100 SDK: everything needed to make add-ins (apps and games) for a jailbroken
CASIO fx-CG100 / Graph Math+, set up so an AI can write them for you.

## With a chat AI (Claude, ChatGPT ...): no install to start

1. Open a new chat. Attach or paste **llms-full.txt** (the whole file).
2. Say what you want, for example: *"Using this SDK, make me a snake game for my fx-CG100.
   Give me every file."*
3. It gives you a folder: `CMakeLists.txt`, `src/main.c`, `test/keys.txt` (copy the icons from
   `hello/assets/`). To build it you need one of:
   - **Linux or WSL**: unzip this, put the folder next to `hello/`, then
     `tools/get-toolchain.sh` once and `./check.sh <folder>`. (The compiler goes to
     `~/.local/share/cg100-toolchain`; if you put it elsewhere, `export CG100_TOOLCHAIN=<folder>`
     in every shell.) You get `<folder>/<Name>.g3a`.
   - **GitHub, in the browser**: put this SDK in a GitHub repository, upload the folder, and the
     Actions tab builds it: download the `.g3a` from the run's Artifacts (README.md, "No Linux?").
4. If `check.sh` prints FAIL lines, or a picture in `<folder>/sim-out/` looks wrong, paste that
   back to the AI and ask it to fix it.

## With Claude Code (or another coding agent): it builds and looks for you

Unzip, open a terminal in the folder, start `claude`, and say what you want. It reads
`AGENTS.md`, writes the add-in, runs it in the simulator (`./sim.sh`), looks at the pictures of
each screen, runs `./check.sh`, and tells you where the `.g3a` is. On Linux x86_64 it can fetch
the calculator compiler itself (`tools/get-toolchain.sh`, about 55 MB).

## On the calculator

USB cable, choose USB flash drive mode, copy the `.g3a` to the drive, eject. Then open it from
the add-in menu (MPM, from Casio Unlocked: casio-unlocked.pages.dev).

Only `.g3a` files built with this SDK (or the CG100 gint fork) run on a CG100. Old fx-CG50 /
Prizm `.g3a` files don't.

Everything the simulator shows is simulated: it has not run on a calculator until you run it.

## What's inside

    llms-full.txt   the one file for a chat AI: rules, API, keys, limits, mistakes, an example
    START.md        this
    README.md       the SDK's guide        AGENTS.md   the loop for coding agents
    lib/            the base (lib/cg.h)    hello/      the template
    examples/       snake, settings, notes, plot, timer, dice, each with test/keys.txt and the
                    simulator's picture of its last screen (test/final.png)
    sim.sh sim/     the simulator          check.sh    build + check
    ADDINS.md       other open-source CG100 add-ins
