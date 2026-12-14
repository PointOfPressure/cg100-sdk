# Snake: a game loop, sprites from a PNG and a saved high score.
cmake_minimum_required(VERSION 3.15)
project(Snake VERSION 1.0 LANGUAGES C ASM)
include(${CMAKE_CURRENT_SOURCE_DIR}/../../lib/cg100.cmake)

cg100_addin(TARGET snake FILE "Snake.g3a" NAME "Snake"
  ICON_UNS assets/icon-uns.png ICON_SEL assets/icon-sel.png
  SOURCES src/main.c
  ASSETS assets/sprites.png)
