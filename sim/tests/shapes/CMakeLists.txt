# Simulator test: gint shapes and text options. test/final.png matched the
# fx-CG100 emulator (real gint) pixel for pixel on 14 Dec 2026.
cmake_minimum_required(VERSION 3.15)
project(Shapes VERSION 1.0 LANGUAGES C ASM)
include(${CMAKE_CURRENT_SOURCE_DIR}/../../../lib/cg100.cmake)

cg100_addin(TARGET shapes FILE "Shapes.g3a" NAME "Shapes"
  ICON_UNS assets/icon-uns.png ICON_SEL assets/icon-sel.png
  SOURCES src/main.c)
