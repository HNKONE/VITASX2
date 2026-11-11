# SPDX-License-Identifier: GPL-3.0-or-later
# Isolate the unchanged upstream architecture checks from platform/dependency checks.
cmake_minimum_required(VERSION 3.16)
project(PCSX2_ARCHITECTURE_PROBE LANGUAGES C CXX)
if(NOT EXISTS "${PCSX2_SOURCE_DIR}/cmake/BuildParameters.cmake")
  message(FATAL_ERROR "Set PCSX2_SOURCE_DIR to the verified upstream checkout")
endif()
message(STATUS "Probe target: ${CMAKE_SYSTEM_NAME}/${CMAKE_SYSTEM_PROCESSOR}; pointer bytes=${CMAKE_SIZEOF_VOID_P}")
list(PREPEND CMAKE_MODULE_PATH "${PCSX2_SOURCE_DIR}/cmake")
include("${PCSX2_SOURCE_DIR}/cmake/BuildParameters.cmake")
