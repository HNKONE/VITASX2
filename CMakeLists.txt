cmake_minimum_required(VERSION 3.16)
option(VITASX2_VITA "Build the PS Vita VPK" OFF)
option(VITASX2_SANITIZERS "Enable host address/undefined sanitizers" OFF)
if(VITASX2_VITA AND NOT DEFINED CMAKE_TOOLCHAIN_FILE)
  if(NOT DEFINED ENV{VITASDK})
    message(FATAL_ERROR "Set VITASDK to your VitaSDK installation")
  endif()
  set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE FILEPATH "Vita toolchain")
endif()
project(VITASX2 VERSION 0.7.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_custom_target(verify_upstream ALL
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/extract_pcsx2_ops.py" --check
  VERBATIM)
add_library(ee_core STATIC src/ee.cpp src/elf.cpp src/diagnostics.cpp src/extended_tests.cpp src/system_tests.cpp src/mmi_arithmetic_tests.cpp src/mmi_accumulator_tests.cpp src/fpu_tests.cpp src/conversion_tests.cpp)
add_dependencies(ee_core verify_upstream)
target_include_directories(ee_core PUBLIC include PRIVATE third_party/pcsx2)
# PCSX2 represents register lanes with a union. Preserve its aliasing model.
target_compile_options(ee_core PRIVATE -Wall -Wextra -Wno-unused-parameter -fno-strict-aliasing)

add_custom_command(OUTPUT "${CMAKE_BINARY_DIR}/smoke.elf" "${CMAKE_BINARY_DIR}/extended.elf" "${CMAKE_BINARY_DIR}/system.elf" "${CMAKE_BINARY_DIR}/packed.elf" "${CMAKE_BINARY_DIR}/accumulator.elf" "${CMAKE_BINARY_DIR}/cop1.elf" "${CMAKE_BINARY_DIR}/convert.elf"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/make_smoke_elf.py" "${CMAKE_BINARY_DIR}/smoke.elf" "${CMAKE_BINARY_DIR}/extended.elf" "${CMAKE_BINARY_DIR}/system.elf" "${CMAKE_BINARY_DIR}/packed.elf" "${CMAKE_BINARY_DIR}/accumulator.elf" "${CMAKE_BINARY_DIR}/cop1.elf" "${CMAKE_BINARY_DIR}/convert.elf"
  DEPENDS tools/make_smoke_elf.py VERBATIM)
add_custom_target(smoke_elf ALL DEPENDS "${CMAKE_BINARY_DIR}/smoke.elf" "${CMAKE_BINARY_DIR}/extended.elf" "${CMAKE_BINARY_DIR}/system.elf" "${CMAKE_BINARY_DIR}/packed.elf" "${CMAKE_BINARY_DIR}/accumulator.elf" "${CMAKE_BINARY_DIR}/cop1.elf" "${CMAKE_BINARY_DIR}/convert.elf")

if(VITASX2_VITA)
  include("${VITASDK}/share/vita.cmake" REQUIRED)
  add_executable(vitasx2 src/vita_main.cpp third_party/vitasdk/debugScreen.c)
  target_include_directories(vitasx2 PRIVATE third_party/vitasdk)
  target_link_libraries(vitasx2 PRIVATE ee_core SceDisplay_stub SceCtrl_stub SceIofilemgr_stub SceKernelModulemgr_stub SceSysmem_stub)
  target_compile_options(vitasx2 PRIVATE -Wall -Wextra)
  add_dependencies(vitasx2 smoke_elf)
  vita_create_self(eboot.bin vitasx2)
  vita_create_vpk(VITASX2.vpk HNKVITA02 eboot.bin
    VERSION 00.70 NAME "VITASX2 EE Lab"
    FILE "${CMAKE_BINARY_DIR}/smoke.elf" smoke.elf
    FILE "${CMAKE_BINARY_DIR}/extended.elf" extended.elf
    FILE "${CMAKE_BINARY_DIR}/system.elf" system.elf
    FILE "${CMAKE_BINARY_DIR}/packed.elf" packed.elf
    FILE "${CMAKE_BINARY_DIR}/accumulator.elf" accumulator.elf
    FILE "${CMAKE_BINARY_DIR}/cop1.elf" cop1.elf
    FILE "${CMAKE_BINARY_DIR}/convert.elf" convert.elf
    FILE assets/icon0.png sce_sys/icon0.png
    FILE assets/bg.png sce_sys/livearea/contents/bg.png
    FILE assets/startup.png sce_sys/livearea/contents/startup.png
    FILE assets/template.xml sce_sys/livearea/contents/template.xml)
else()
  add_executable(vitasx2_host src/host_main.cpp)
  target_link_libraries(vitasx2_host PRIVATE ee_core)
  if(VITASX2_SANITIZERS)
    foreach(target ee_core vitasx2_host)
      target_compile_options(${target} PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
    endforeach()
    target_link_options(vitasx2_host PRIVATE -fsanitize=address,undefined)
  endif()
  enable_testing()
  add_test(NAME ee_selftest COMMAND vitasx2_host --selftest)
  add_test(NAME benchmark COMMAND vitasx2_host --benchmark)
  add_test(NAME smoke_elf COMMAND vitasx2_host --smoke-check "${CMAKE_BINARY_DIR}/smoke.elf")
  add_test(NAME extended_elf COMMAND vitasx2_host --extended-check "${CMAKE_BINARY_DIR}/extended.elf")
  add_test(NAME system_elf COMMAND vitasx2_host --system-check "${CMAKE_BINARY_DIR}/system.elf")
  add_test(NAME packed_elf COMMAND vitasx2_host --packed-check "${CMAKE_BINARY_DIR}/packed.elf")
  add_test(NAME accumulator_elf COMMAND vitasx2_host --accumulator-check "${CMAKE_BINARY_DIR}/accumulator.elf")
  add_test(NAME cop1_elf COMMAND vitasx2_host --cop1-check "${CMAKE_BINARY_DIR}/cop1.elf")
  add_test(NAME convert_elf COMMAND vitasx2_host --convert-check "${CMAKE_BINARY_DIR}/convert.elf")
endif()
