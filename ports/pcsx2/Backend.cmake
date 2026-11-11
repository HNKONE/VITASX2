# SPDX-License-Identifier: GPL-3.0-or-later
# Build the actual upstream project in its own CMAKE_SOURCE_DIR, never the lab.
project(VITASX2_PCSX2_PORT LANGUAGES C CXX)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(VITASX2_PCSX2_SOURCE "${CMAKE_SOURCE_DIR}/upstream/pcsx2" CACHE PATH "Pinned complete PCSX2 checkout")
execute_process(
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/verify_pcsx2_base.py" --source "${VITASX2_PCSX2_SOURCE}"
  RESULT_VARIABLE source_result OUTPUT_VARIABLE source_status ERROR_VARIABLE source_error)
if(NOT source_result EQUAL 0)
  message(FATAL_ERROR "${source_status}${source_error}")
endif()
message(STATUS "${source_status}")

if(VITASX2_VITA OR CMAKE_SYSTEM_NAME STREQUAL "Generic" OR CMAKE_SIZEOF_VOID_P LESS 8)
  message(FATAL_ERROR
    "The full PCSX2 backend has no ARMv7/PS Vita host port yet. "
    "Upstream supports x86-64/ARM64, and VitaSDK uses 32-bit armv7-a. "
    "No PCSX2 VPK is generated. See ports/pcsx2/README.md. "
    "The older diagnostic application is explicitly available with -DVITASX2_BACKEND=LAB.")
endif()

option(VITASX2_PCSX2_QT "Build the complete upstream desktop application (requires Qt dependencies)" ON)
option(VITASX2_PCSX2_TESTS "Build upstream PCSX2 unit tests" ON)
set(VITASX2_PCSX2_PREFIX_PATH "${CMAKE_PREFIX_PATH}" CACHE STRING "PCSX2 dependency installation prefix(es)")
string(REPLACE ";" "|" pcsx2_prefix "${VITASX2_PCSX2_PREFIX_PATH}")
set(pcsx2_cmake_args
  "-DCMAKE_BUILD_TYPE:STRING=${CMAKE_BUILD_TYPE}"
  "-DCMAKE_C_COMPILER:FILEPATH=${CMAKE_C_COMPILER}"
  "-DCMAKE_CXX_COMPILER:FILEPATH=${CMAKE_CXX_COMPILER}"
  "-DCMAKE_PREFIX_PATH:STRING=${pcsx2_prefix}"
  "-DENABLE_QT_UI:BOOL=${VITASX2_PCSX2_QT}"
  "-DENABLE_TESTS:BOOL=${VITASX2_PCSX2_TESTS}")
if(CMAKE_TOOLCHAIN_FILE)
  list(APPEND pcsx2_cmake_args "-DCMAKE_TOOLCHAIN_FILE:FILEPATH=${CMAKE_TOOLCHAIN_FILE}")
endif()
include(ExternalProject)
ExternalProject_Add(pcsx2_backend
  SOURCE_DIR "${VITASX2_PCSX2_SOURCE}"
  BINARY_DIR "${CMAKE_BINARY_DIR}/pcsx2"
  DOWNLOAD_COMMAND ""
  UPDATE_COMMAND ""
  PATCH_COMMAND ""
  LIST_SEPARATOR "|"
  CMAKE_CACHE_ARGS ${pcsx2_cmake_args}
  INSTALL_COMMAND "")
add_custom_target(pcsx2_source_verify
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/verify_pcsx2_base.py" --source "${VITASX2_PCSX2_SOURCE}"
  VERBATIM)
add_dependencies(pcsx2_backend pcsx2_source_verify)
message(STATUS "Backend=PCSX2: actual upstream build; no EE Lab fallback. Build target: pcsx2_backend")
