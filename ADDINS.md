# Open-source add-ins for the fx-CG100 / Graph Math+

Source code that runs on the CG100, to read and learn from. Old fx-CG50 / Prizm `.g3a` files and
their source (libfxcg, PrizmSDK, `Bdisp_*`, `GetKey`) do **not** run on the CG100: the OS has no
syscall table any more, and stock gint has no OS 02.20 support. Only code built with the CG100
gint fork runs.

| Add-in | What it is | Source | Runs on a CG100 |
|---|---|---|---|
| This SDK's examples | snake, settings, notes, plot, timer, dice, hello | `examples/`, `hello/` | Built and simulated here; checked in the fx-CG100 emulator; not yet run on a calculator |
| CG100+ | A full calculator OS replacement as an add-in, on this SDK's `lib/` | [github.com/PointOfPressure/cg100-plus](https://github.com/PointOfPressure/cg100-plus) (LGPL-3.0) | Yes (its author's daily use) |
| CGDoom for the fx-CG100 | Doom, with the CG100 gint fork and its platform notes (`docs/PLATFORM.md`, `docs/DEVELOPMENT.md`) | [github.com/cheparukhin/cgdoom-cg100](https://github.com/cheparukhin/cgdoom-cg100) (GPL-2.0) | Yes (its README) |
| gint, CG100 fork | The kernel every add-in here runs on | in cgdoom-cg100 (`src/gint`, toolchain) | Yes |
| Squish It | A file compressor for the fx-CG100 / Graph Math+, needs MPM | [git-slyvtt.duckdns.org/sylvain/SquishIt](https://git-slyvtt.duckdns.org/sylvain/SquishIt) | Its author says so; not checked here |
| KhiCAS | Computer algebra (Giac), with a Graph Math+ build under MPM | [xcas.univ-grenoble-alpes.fr](https://xcas.univ-grenoble-alpes.fr/backup/casio/khicasioen.html) | Its author says so; not checked here. A different base (not gint + cg.h) |

When you read other add-ins' code for ideas, keep to this SDK's rules (`llms-full.txt` section 0):
code written for other bases uses calls that freeze a CG100.

Know another one, with source, that runs on a CG100? Add it here with where it was checked.
