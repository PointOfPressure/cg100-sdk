# Notes: typing text with the calculator's keys, kept in files.
cmake_minimum_required(VERSION 3.15)
project(Notes VERSION 1.0 LANGUAGES C ASM)
include(${CMAKE_CURRENT_SOURCE_DIR}/../../lib/cg100.cmake)

cg100_addin(TARGET notes FILE "Notes.g3a" NAME "Notes"
  ICON_UNS assets/icon-uns.png ICON_SEL assets/icon-sel.png
  SOURCES src/main.c)
