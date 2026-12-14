# Settings: a menu, a scrolling list of options, settings kept in a file.
cmake_minimum_required(VERSION 3.15)
project(Settings VERSION 1.0 LANGUAGES C ASM)
include(${CMAKE_CURRENT_SOURCE_DIR}/../../lib/cg100.cmake)

cg100_addin(TARGET settings FILE "Settings.g3a" NAME "Settings"
  ICON_UNS assets/icon-uns.png ICON_SEL assets/icon-sel.png
  SOURCES src/main.c)
