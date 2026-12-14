# Dice: written from llms-full.txt alone, as a test of that file (REPORT-ai1.md).
cmake_minimum_required(VERSION 3.15)
project(Dice VERSION 1.0 LANGUAGES C ASM)
include(${CMAKE_CURRENT_SOURCE_DIR}/../../lib/cg100.cmake)

cg100_addin(TARGET dice FILE "Dice.g3a" NAME "Dice"
  ICON_UNS assets/icon-uns.png ICON_SEL assets/icon-sel.png
  SOURCES src/main.c)
