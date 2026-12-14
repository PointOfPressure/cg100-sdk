# Timer: a stopwatch with laps and a countdown timer.
cmake_minimum_required(VERSION 3.15)
project(Timer VERSION 1.0 LANGUAGES C ASM)
include(${CMAKE_CURRENT_SOURCE_DIR}/../../lib/cg100.cmake)

cg100_addin(TARGET timer FILE "Timer.g3a" NAME "Timer"
  ICON_UNS assets/icon-uns.png ICON_SEL assets/icon-sel.png
  SOURCES src/main.c)
