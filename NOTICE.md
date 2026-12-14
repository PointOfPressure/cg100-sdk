# Licences

Everything here is free software under the **GNU Lesser General Public License v3.0 or later** (LICENSE, which
builds on COPYING, the GPL v3), unless a file or folder says otherwise.

Exception: `lib/tlb/` is copied from CGDoom's fx-CG100 port (Sasha Cheparukhin, github.com/cheparukhin/cgdoom-cg100)
and stays under its own licence, **GPL-2.0** (see the file headers). An add-in that links it is covered by that
licence too.

CASIO, fx-CG100 and Graph Math+ are trademarks of CASIO COMPUTER CO., LTD. This project is not affiliated with or
endorsed by CASIO.

The simulator (`sim/`) is our own code. Its `gint/display.h` declares gint's drawing API with gint's names and
signatures (gint by Lephenixnoir, git.planet-casio.com/Lephenixnoir/gint), and its lines, circles, ellipses and
polygons step the way gint's do so that pictures match the calculator; the circle and ellipse methods are
Alois Zingl's (members.chello.at/~easyfilter/bresenham.html).
