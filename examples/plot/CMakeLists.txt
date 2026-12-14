# Plot: graphs of a few functions, with panning and zooming.
cmake_minimum_required(VERSION 3.15)
project(Plot VERSION 1.0 LANGUAGES C ASM)
include(${CMAKE_CURRENT_SOURCE_DIR}/../../lib/cg100.cmake)

cg100_addin(TARGET plot FILE "Plot.g3a" NAME "Plot"
  ICON_UNS assets/icon-uns.png ICON_SEL assets/icon-sel.png
  SOURCES src/main.c)
