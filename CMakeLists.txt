cmake_minimum_required(VERSION 3.16)
option(VITASX2_VITA "Build the PS Vita VPK" OFF)
option(VITASX2_SANITIZERS "Enable host address/undefined sanitizers" OFF)
if(VITASX2_VITA AND NOT DEFINED CMAKE_TOOLCHAIN_FILE)
  if(NOT DEFINED ENV{VITASDK})
    message(FATAL_ERROR "Set VITASDK to your VitaSDK installation")
  endif()
  set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE FILEPATH "Vita toolchain")
endif()
project(VITASX2 VERSION 0.81.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(VITASX2_ZIG "" CACHE FILEPATH "Pinned Zig 0.13.0 compiler for the freestanding guest")
set(VITASX2_HOMEBREW_ELF "" CACHE FILEPATH "Already compiled original homebrew fixture")
if(VITASX2_ZIG)
  if(VITASX2_HOMEBREW_ELF)
    message(FATAL_ERROR "Choose VITASX2_ZIG or VITASX2_HOMEBREW_ELF")
  endif()
  set(HOMEBREW_ELF "${CMAKE_BINARY_DIR}/homebrew.elf")
  add_custom_command(OUTPUT "${HOMEBREW_ELF}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/build_homebrew.py"
      --zig "${VITASX2_ZIG}" --output "${HOMEBREW_ELF}"
    DEPENDS homebrew/start.S homebrew/tiles.c homebrew/link.ld tools/build_homebrew.py VERBATIM)
  add_custom_target(homebrew_elf ALL DEPENDS "${HOMEBREW_ELF}")
elseif(VITASX2_HOMEBREW_ELF)
  get_filename_component(HOMEBREW_SOURCE "${VITASX2_HOMEBREW_ELF}" ABSOLUTE)
  if(NOT EXISTS "${HOMEBREW_SOURCE}")
    message(FATAL_ERROR "Compiled homebrew ELF does not exist")
  endif()
  configure_file("${HOMEBREW_SOURCE}" "${CMAKE_BINARY_DIR}/homebrew.elf" COPYONLY)
  set(HOMEBREW_ELF "${CMAKE_BINARY_DIR}/homebrew.elf")
  add_custom_target(homebrew_elf ALL DEPENDS "${HOMEBREW_ELF}")
elseif(VITASX2_VITA)
  message(FATAL_ERROR "Vita package requires the compiled homebrew ELF")
else()
  message(STATUS "Compiled guest not configured; use -DVITASX2_ZIG=/path/to/zig for integration checks")
endif()

add_custom_target(verify_upstream ALL
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/extract_pcsx2_ops.py" --check
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/verify_softfloat.py"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/make_fpu_vectors.py" --check
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/make_fpu_unit_vectors.py" --check
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/make_fpu_accumulate_vectors.py" --check
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/make_word_mac_vectors.py" --check
  VERBATIM)
set(SF_ROOT "${CMAKE_SOURCE_DIR}/third_party/softfloat")
add_library(softfloat STATIC
  ${SF_ROOT}/source/f32_add.c ${SF_ROOT}/source/f32_sub.c ${SF_ROOT}/source/f32_mul.c
  ${SF_ROOT}/source/f32_div.c ${SF_ROOT}/source/f32_sqrt.c
  ${SF_ROOT}/source/s_approxRecip32_1.c ${SF_ROOT}/source/s_approxRecip_1Ks.c
  ${SF_ROOT}/source/s_approxRecipSqrt32_1.c ${SF_ROOT}/source/s_approxRecipSqrt_1Ks.c
  ${SF_ROOT}/source/s_addMagsF32.c ${SF_ROOT}/source/s_subMagsF32.c
  ${SF_ROOT}/source/s_roundPackToF32.c ${SF_ROOT}/source/s_normRoundPackToF32.c
  ${SF_ROOT}/source/s_normSubnormalF32Sig.c ${SF_ROOT}/source/softfloat_state.c
  ${SF_ROOT}/source/ARM-VFPv2/softfloat_raiseFlags.c ${SF_ROOT}/source/ARM-VFPv2/s_propagateNaNF32UI.c)
target_include_directories(softfloat PUBLIC ${SF_ROOT}/source/include PRIVATE ${SF_ROOT} ${SF_ROOT}/source/ARM-VFPv2)
target_compile_definitions(softfloat PRIVATE INLINE_LEVEL=5)
set_property(TARGET softfloat PROPERTY C_STANDARD 99)
add_dependencies(softfloat verify_upstream)
add_library(ee_core STATIC src/ee.cpp src/ee_timers.cpp src/bootstrap_kernel.cpp src/bootstrap_intc.cpp src/bootstrap_dmac.cpp src/bootstrap_sif.cpp src/bootstrap_semaphore.cpp src/bootstrap_threads.cpp src/graphics_elf.cpp src/qualification.cpp src/elf.cpp src/rom.cpp src/diagnostics.cpp src/extended_tests.cpp src/system_tests.cpp src/mmi_arithmetic_tests.cpp src/mmi_accumulator_tests.cpp src/fpu_tests.cpp src/conversion_tests.cpp src/fpu_math.cpp src/fpu_arithmetic_tests.cpp src/fpu_unit_tests.cpp src/fpu_accumulate_tests.cpp src/mmi_horizontal_tests.cpp src/mmi_word_mac_tests.cpp src/rom_tests.cpp src/boot_tests.cpp src/cp0_control_tests.cpp src/intc_tests.cpp src/interrupt_tests.cpp src/intc_lane_tests.cpp src/iop.cpp src/iop_tests.cpp src/iop_exception_tests.cpp src/iop_rom_tests.cpp src/iop_interrupt_tests.cpp src/iop_merge_tests.cpp src/iop_local_tests.cpp src/iop_elf.cpp src/iop_elf_tests.cpp src/gif.cpp src/gif_tests.cpp src/gif_packed_tests.cpp src/gif_reglist_tests.cpp src/gif_dma.cpp src/gif_dma_tests.cpp src/gif_chain_tests.cpp src/gif_callret_tests.cpp src/gif_triangle_tests.cpp src/gif_gouraud_tests.cpp src/gif_strip_fan_tests.cpp src/gif_adc_tests.cpp src/gif_line_tests.cpp src/gif_blend_tests.cpp src/gif_alpha_test_tests.cpp src/gif_destination_alpha_tests.cpp src/gif_depth_tests.cpp src/gif_texture_tests.cpp src/gif_tfx_tests.cpp src/gif_address_tests.cpp src/gif_uv_tests.cpp src/gif_filter_tests.cpp src/gif_textured_triangle_tests.cpp src/gif_textured_line_tests.cpp src/gif_size_tests.cpp src/gif_fog_tests.cpp src/gif_xyzf_tests.cpp src/gif_scanmask_tests.cpp src/gif_prmode_tests.cpp src/gif_copy_tests.cpp src/gif_direction_tests.cpp src/gif_texa_tests.cpp src/gif_image24_tests.cpp src/gif_copy24_tests.cpp src/gif_frame24_tests.cpp src/sif.cpp src/sif0_dma.cpp src/sif1_dma.cpp src/sif_tests.cpp src/sif_control_tests.cpp src/runner.cpp src/sif_runner_tests.cpp)
target_link_libraries(ee_core PRIVATE softfloat)
add_dependencies(ee_core verify_upstream)
target_include_directories(ee_core PUBLIC include PRIVATE third_party/pcsx2)
# PCSX2 represents register lanes with a union. Preserve its aliasing model.
target_compile_options(ee_core PRIVATE -Wall -Wextra -Wno-unused-parameter -fno-strict-aliasing)

add_custom_command(OUTPUT "${CMAKE_BINARY_DIR}/smoke.elf" "${CMAKE_BINARY_DIR}/extended.elf" "${CMAKE_BINARY_DIR}/system.elf" "${CMAKE_BINARY_DIR}/packed.elf" "${CMAKE_BINARY_DIR}/accumulator.elf" "${CMAKE_BINARY_DIR}/cop1.elf" "${CMAKE_BINARY_DIR}/convert.elf" "${CMAKE_BINARY_DIR}/arithmetic.elf" "${CMAKE_BINARY_DIR}/divide_unit.elf" "${CMAKE_BINARY_DIR}/composed.elf" "${CMAKE_BINARY_DIR}/horizontal.elf" "${CMAKE_BINARY_DIR}/word_mac.elf" "${CMAKE_BINARY_DIR}/rom_vector.elf" "${CMAKE_BINARY_DIR}/control.elf" "${CMAKE_BINARY_DIR}/intc.elf" "${CMAKE_BINARY_DIR}/interrupt.elf" "${CMAKE_BINARY_DIR}/intc_lanes.elf"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/make_smoke_elf.py" "${CMAKE_BINARY_DIR}/smoke.elf" "${CMAKE_BINARY_DIR}/extended.elf" "${CMAKE_BINARY_DIR}/system.elf" "${CMAKE_BINARY_DIR}/packed.elf" "${CMAKE_BINARY_DIR}/accumulator.elf" "${CMAKE_BINARY_DIR}/cop1.elf" "${CMAKE_BINARY_DIR}/convert.elf" "${CMAKE_BINARY_DIR}/arithmetic.elf" "${CMAKE_BINARY_DIR}/divide_unit.elf" "${CMAKE_BINARY_DIR}/composed.elf" "${CMAKE_BINARY_DIR}/horizontal.elf" "${CMAKE_BINARY_DIR}/word_mac.elf" "${CMAKE_BINARY_DIR}/rom_vector.elf" "${CMAKE_BINARY_DIR}/control.elf" "${CMAKE_BINARY_DIR}/intc.elf" "${CMAKE_BINARY_DIR}/interrupt.elf" "${CMAKE_BINARY_DIR}/intc_lanes.elf"
  DEPENDS tools/make_smoke_elf.py VERBATIM)
add_custom_target(smoke_elf ALL DEPENDS "${CMAKE_BINARY_DIR}/smoke.elf" "${CMAKE_BINARY_DIR}/extended.elf" "${CMAKE_BINARY_DIR}/system.elf" "${CMAKE_BINARY_DIR}/packed.elf" "${CMAKE_BINARY_DIR}/accumulator.elf" "${CMAKE_BINARY_DIR}/cop1.elf" "${CMAKE_BINARY_DIR}/convert.elf" "${CMAKE_BINARY_DIR}/arithmetic.elf" "${CMAKE_BINARY_DIR}/divide_unit.elf" "${CMAKE_BINARY_DIR}/composed.elf" "${CMAKE_BINARY_DIR}/horizontal.elf" "${CMAKE_BINARY_DIR}/word_mac.elf" "${CMAKE_BINARY_DIR}/rom_vector.elf" "${CMAKE_BINARY_DIR}/control.elf" "${CMAKE_BINARY_DIR}/intc.elf" "${CMAKE_BINARY_DIR}/interrupt.elf" "${CMAKE_BINARY_DIR}/intc_lanes.elf")

add_custom_command(OUTPUT "${CMAKE_BINARY_DIR}/boot.rom"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/make_boot_rom.py" "${CMAKE_BINARY_DIR}/boot.rom"
  DEPENDS tools/make_boot_rom.py VERBATIM)
add_custom_target(boot_rom_file ALL
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/make_boot_rom.py" --check "${CMAKE_BINARY_DIR}/boot.rom"
  DEPENDS "${CMAKE_BINARY_DIR}/boot.rom" VERBATIM)

add_custom_command(OUTPUT "${CMAKE_BINARY_DIR}/iop_boot.rom"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/make_iop_boot_rom.py" "${CMAKE_BINARY_DIR}/iop_boot.rom"
  DEPENDS tools/make_iop_boot_rom.py VERBATIM)
add_custom_target(iop_boot_rom_file ALL
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/make_iop_boot_rom.py" --check "${CMAKE_BINARY_DIR}/iop_boot.rom"
  DEPENDS "${CMAKE_BINARY_DIR}/iop_boot.rom" VERBATIM)

add_custom_command(OUTPUT "${CMAKE_BINARY_DIR}/iop_smoke.elf"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/make_iop_elf.py" "${CMAKE_BINARY_DIR}/iop_smoke.elf"
  DEPENDS tools/make_iop_elf.py VERBATIM)
add_custom_target(iop_elf_file ALL
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/make_iop_elf.py" --check "${CMAKE_BINARY_DIR}/iop_smoke.elf"
  DEPENDS "${CMAKE_BINARY_DIR}/iop_smoke.elf" VERBATIM)

if(VITASX2_VITA)
  include("${VITASDK}/share/vita.cmake" REQUIRED)
  add_executable(vitasx2 src/vita_main.cpp third_party/vitasdk/debugScreen.c)
  target_include_directories(vitasx2 PRIVATE third_party/vitasdk)
  target_link_libraries(vitasx2 PRIVATE ee_core SceDisplay_stub SceCtrl_stub SceIofilemgr_stub SceKernelModulemgr_stub SceSysmem_stub)
  target_compile_options(vitasx2 PRIVATE -Wall -Wextra)
  # SCE metadata is appended after the read-only segment by vita-elf-create.
  target_link_options(vitasx2 PRIVATE "LINKER:-T,${CMAKE_SOURCE_DIR}/cmake/vita-sce-gap.ld")
  set_property(TARGET vitasx2 APPEND PROPERTY LINK_DEPENDS "${CMAKE_SOURCE_DIR}/cmake/vita-sce-gap.ld")
  add_dependencies(vitasx2 homebrew_elf smoke_elf boot_rom_file iop_boot_rom_file iop_elf_file)
  vita_create_self(eboot.bin vitasx2)
  vita_create_vpk(VITASX2.vpk HNKVITA02 eboot.bin
    VERSION 08.10 NAME "VITASX2 EE Lab"
    FILE "${HOMEBREW_ELF}" homebrew.elf
    FILE "${CMAKE_BINARY_DIR}/boot.rom" boot.rom
    FILE "${CMAKE_BINARY_DIR}/iop_boot.rom" iop_boot.rom
    FILE "${CMAKE_BINARY_DIR}/iop_smoke.elf" iop_smoke.elf
    FILE "${CMAKE_BINARY_DIR}/smoke.elf" smoke.elf
    FILE "${CMAKE_BINARY_DIR}/extended.elf" extended.elf
    FILE "${CMAKE_BINARY_DIR}/system.elf" system.elf
    FILE "${CMAKE_BINARY_DIR}/packed.elf" packed.elf
    FILE "${CMAKE_BINARY_DIR}/accumulator.elf" accumulator.elf
    FILE "${CMAKE_BINARY_DIR}/cop1.elf" cop1.elf
    FILE "${CMAKE_BINARY_DIR}/convert.elf" convert.elf
    FILE "${CMAKE_BINARY_DIR}/arithmetic.elf" arithmetic.elf
    FILE "${CMAKE_BINARY_DIR}/divide_unit.elf" divide_unit.elf
    FILE "${CMAKE_BINARY_DIR}/composed.elf" composed.elf
    FILE "${CMAKE_BINARY_DIR}/horizontal.elf" horizontal.elf
    FILE "${CMAKE_BINARY_DIR}/word_mac.elf" word_mac.elf
    FILE "${CMAKE_BINARY_DIR}/rom_vector.elf" rom_vector.elf
    FILE "${CMAKE_BINARY_DIR}/control.elf" control.elf
    FILE "${CMAKE_BINARY_DIR}/intc.elf" intc.elf
    FILE "${CMAKE_BINARY_DIR}/interrupt.elf" interrupt.elf
    FILE "${CMAKE_BINARY_DIR}/intc_lanes.elf" intc_lanes.elf
    FILE third_party/softfloat/COPYING.txt licenses/SoftFloat.txt
    FILE LICENSE licenses/GPL-3.0.txt
    FILE THIRD_PARTY.md licenses/THIRD_PARTY.md
    FILE third_party/vitasdk/debugScreenFont.c licenses/debugScreenFont.c
    FILE assets/icon0.png sce_sys/icon0.png
    FILE assets/bg.png sce_sys/livearea/contents/bg.png
    FILE assets/startup.png sce_sys/livearea/contents/startup.png
    FILE assets/template.xml sce_sys/livearea/contents/template.xml)
else()
  add_executable(vitasx2_host src/host_main.cpp)
  target_link_libraries(vitasx2_host PRIVATE ee_core)
  if(HOMEBREW_ELF)
    add_executable(vitasx2_ram_alias_tests tests/ram_alias_tests.cpp)
    target_link_libraries(vitasx2_ram_alias_tests PRIVATE ee_core)
    target_compile_options(vitasx2_ram_alias_tests PRIVATE -Wall -Wextra)
    add_executable(vitasx2_sif1_tests tests/sif1_dma_tests.cpp)
    target_link_libraries(vitasx2_sif1_tests PRIVATE ee_core)
    target_compile_options(vitasx2_sif1_tests PRIVATE -Wall -Wextra)
    add_dependencies(vitasx2_sif1_tests homebrew_elf)
    add_executable(vitasx2_dmac_reset_tests tests/dmac_reset_tests.cpp)
    target_link_libraries(vitasx2_dmac_reset_tests PRIVATE ee_core)
    target_compile_options(vitasx2_dmac_reset_tests PRIVATE -Wall -Wextra)
    add_dependencies(vitasx2_dmac_reset_tests homebrew_elf)
    add_executable(vitasx2_sif_rpc_tests tests/sif_rpc_tests.cpp)
    target_link_libraries(vitasx2_sif_rpc_tests PRIVATE ee_core)
    target_compile_options(vitasx2_sif_rpc_tests PRIVATE -Wall -Wextra)
    add_dependencies(vitasx2_sif_rpc_tests homebrew_elf)
    add_executable(vitasx2_sif_register_tests tests/sif_register_tests.cpp)
    target_link_libraries(vitasx2_sif_register_tests PRIVATE ee_core)
    target_compile_options(vitasx2_sif_register_tests PRIVATE -Wall -Wextra)
    add_dependencies(vitasx2_sif_register_tests homebrew_elf)
    add_executable(vitasx2_dmac_tests tests/dmac_interrupt_tests.cpp)
    target_link_libraries(vitasx2_dmac_tests PRIVATE ee_core)
    target_compile_options(vitasx2_dmac_tests PRIVATE -Wall -Wextra)
    add_dependencies(vitasx2_dmac_tests homebrew_elf)
    add_executable(vitasx2_sif0_tests tests/sif0_dma_tests.cpp)
    target_link_libraries(vitasx2_sif0_tests PRIVATE ee_core)
    target_compile_options(vitasx2_sif0_tests PRIVATE -Wall -Wextra)
    add_dependencies(vitasx2_sif0_tests homebrew_elf)
    add_executable(vitasx2_osd_tests tests/osd_config_tests.cpp)
    target_link_libraries(vitasx2_osd_tests PRIVATE ee_core)
    target_compile_options(vitasx2_osd_tests PRIVATE -Wall -Wextra)
    add_dependencies(vitasx2_osd_tests homebrew_elf)
    add_executable(vitasx2_thread_tests tests/thread_scheduler_tests.cpp)
    target_link_libraries(vitasx2_thread_tests PRIVATE ee_core)
    target_compile_options(vitasx2_thread_tests PRIVATE -Wall -Wextra)
    add_dependencies(vitasx2_thread_tests homebrew_elf)
    add_executable(vitasx2_semaphore_tests tests/semaphore_tests.cpp)
    target_link_libraries(vitasx2_semaphore_tests PRIVATE ee_core)
    target_compile_options(vitasx2_semaphore_tests PRIVATE -Wall -Wextra)
    add_dependencies(vitasx2_semaphore_tests homebrew_elf)
    add_executable(vitasx2_intc_list_tests tests/intc_handlers_tests.cpp)
    target_link_libraries(vitasx2_intc_list_tests PRIVATE ee_core)
    target_compile_options(vitasx2_intc_list_tests PRIVATE -Wall -Wextra)
    add_dependencies(vitasx2_intc_list_tests homebrew_elf)
    add_executable(vitasx2_intc12_tests tests/intc12_dispatch_tests.cpp)
    target_link_libraries(vitasx2_intc12_tests PRIVATE ee_core)
    target_compile_options(vitasx2_intc12_tests PRIVATE -Wall -Wextra)
    add_dependencies(vitasx2_intc12_tests homebrew_elf)
    add_executable(vitasx2_dispatch_tests tests/syscall_dispatch_tests.cpp)
    target_link_libraries(vitasx2_dispatch_tests PRIVATE ee_core)
    target_compile_options(vitasx2_dispatch_tests PRIVATE -Wall -Wextra)
    add_dependencies(vitasx2_dispatch_tests homebrew_elf)
    add_executable(vitasx2_timer_tests tests/ee_timers_tests.cpp)
    target_link_libraries(vitasx2_timer_tests PRIVATE ee_core)
    target_compile_options(vitasx2_timer_tests PRIVATE -Wall -Wextra)
    add_dependencies(vitasx2_timer_tests homebrew_elf)
    add_executable(vitasx2_bootstrap_tests tests/bootstrap_kernel_tests.cpp)
    target_link_libraries(vitasx2_bootstrap_tests PRIVATE ee_core)
    target_compile_options(vitasx2_bootstrap_tests PRIVATE -Wall -Wextra)
    add_dependencies(vitasx2_bootstrap_tests homebrew_elf)
    add_executable(vitasx2_ee_elf_tests tests/ee_elf_profile_tests.cpp)
    target_link_libraries(vitasx2_ee_elf_tests PRIVATE ee_core)
    target_compile_options(vitasx2_ee_elf_tests PRIVATE -Wall -Wextra)
    add_dependencies(vitasx2_ee_elf_tests homebrew_elf)
    add_executable(vitasx2_graphics_elf_tests tests/graphics_elf_file_tests.cpp)
    target_link_libraries(vitasx2_graphics_elf_tests PRIVATE ee_core)
    target_compile_options(vitasx2_graphics_elf_tests PRIVATE -Wall -Wextra)
    add_dependencies(vitasx2_graphics_elf_tests homebrew_elf)
    if(VITASX2_SANITIZERS)
      target_compile_options(vitasx2_ram_alias_tests PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
      target_link_options(vitasx2_ram_alias_tests PRIVATE -fsanitize=address,undefined)
      target_compile_options(vitasx2_sif1_tests PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
      target_link_options(vitasx2_sif1_tests PRIVATE -fsanitize=address,undefined)
      target_compile_options(vitasx2_dmac_reset_tests PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
      target_link_options(vitasx2_dmac_reset_tests PRIVATE -fsanitize=address,undefined)
      target_compile_options(vitasx2_sif_rpc_tests PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
      target_link_options(vitasx2_sif_rpc_tests PRIVATE -fsanitize=address,undefined)
      target_compile_options(vitasx2_sif_register_tests PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
      target_link_options(vitasx2_sif_register_tests PRIVATE -fsanitize=address,undefined)
      target_compile_options(vitasx2_dmac_tests PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
      target_link_options(vitasx2_dmac_tests PRIVATE -fsanitize=address,undefined)
      target_compile_options(vitasx2_sif0_tests PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
      target_link_options(vitasx2_sif0_tests PRIVATE -fsanitize=address,undefined)
      target_compile_options(vitasx2_osd_tests PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
      target_link_options(vitasx2_osd_tests PRIVATE -fsanitize=address,undefined)
      target_compile_options(vitasx2_thread_tests PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
      target_link_options(vitasx2_thread_tests PRIVATE -fsanitize=address,undefined)
      target_compile_options(vitasx2_semaphore_tests PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
      target_link_options(vitasx2_semaphore_tests PRIVATE -fsanitize=address,undefined)
      target_compile_options(vitasx2_intc_list_tests PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
      target_link_options(vitasx2_intc_list_tests PRIVATE -fsanitize=address,undefined)
      target_compile_options(vitasx2_intc12_tests PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
      target_link_options(vitasx2_intc12_tests PRIVATE -fsanitize=address,undefined)
      target_compile_options(vitasx2_dispatch_tests PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
      target_link_options(vitasx2_dispatch_tests PRIVATE -fsanitize=address,undefined)
      target_compile_options(vitasx2_timer_tests PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
      target_link_options(vitasx2_timer_tests PRIVATE -fsanitize=address,undefined)
      target_compile_options(vitasx2_bootstrap_tests PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
      target_link_options(vitasx2_bootstrap_tests PRIVATE -fsanitize=address,undefined)
      target_compile_options(vitasx2_ee_elf_tests PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
      target_link_options(vitasx2_ee_elf_tests PRIVATE -fsanitize=address,undefined)
      target_compile_options(vitasx2_graphics_elf_tests PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
      target_link_options(vitasx2_graphics_elf_tests PRIVATE -fsanitize=address,undefined)
    endif()
  endif()
  add_executable(vitasx2_cache_tests tests/cache_hit_tests.cpp)
  target_link_libraries(vitasx2_cache_tests PRIVATE ee_core)
  target_compile_options(vitasx2_cache_tests PRIVATE -Wall -Wextra)
  add_executable(vitasx2_branch_tests tests/branch_link_tests.cpp)
  target_link_libraries(vitasx2_branch_tests PRIVATE ee_core)
  target_compile_options(vitasx2_branch_tests PRIVATE -Wall -Wextra)
  add_executable(vitasx2_rom_file_tests tests/rom_file_tests.cpp)
  target_link_libraries(vitasx2_rom_file_tests PRIVATE ee_core)
  add_executable(vitasx2_iop_rom_file_tests tests/iop_rom_file_tests.cpp)
  target_link_libraries(vitasx2_iop_rom_file_tests PRIVATE ee_core)
  add_executable(vitasx2_iop_elf_file_tests tests/iop_elf_file_tests.cpp)
  target_link_libraries(vitasx2_iop_elf_file_tests PRIVATE ee_core)
  add_dependencies(vitasx2_host boot_rom_file iop_boot_rom_file iop_elf_file)
  if(VITASX2_SANITIZERS)
    foreach(target softfloat ee_core vitasx2_host vitasx2_cache_tests vitasx2_branch_tests vitasx2_rom_file_tests vitasx2_iop_rom_file_tests vitasx2_iop_elf_file_tests)
      target_compile_options(${target} PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
    endforeach()
    target_link_options(vitasx2_cache_tests PRIVATE -fsanitize=address,undefined)
    target_link_options(vitasx2_branch_tests PRIVATE -fsanitize=address,undefined)
    target_link_options(vitasx2_host PRIVATE -fsanitize=address,undefined)
    target_link_options(vitasx2_rom_file_tests PRIVATE -fsanitize=address,undefined)
    target_link_options(vitasx2_iop_rom_file_tests PRIVATE -fsanitize=address,undefined)
    target_link_options(vitasx2_iop_elf_file_tests PRIVATE -fsanitize=address,undefined)
  endif()
  enable_testing()
  add_test(NAME cache_hit COMMAND vitasx2_cache_tests)
  set_tests_properties(cache_hit PROPERTIES LABELS "cpu;regression")
  add_test(NAME branch_link COMMAND vitasx2_branch_tests)
  set_tests_properties(branch_link PROPERTIES LABELS "cpu;regression")
  if(HOMEBREW_ELF)
    add_test(NAME ee_ram_aliases COMMAND vitasx2_ram_alias_tests "${CMAKE_BINARY_DIR}/ram-alias-test.elf")
    add_test(NAME sif1_dma COMMAND vitasx2_sif1_tests "${HOMEBREW_ELF}")
    add_test(NAME sif_registers COMMAND vitasx2_sif_register_tests "${HOMEBREW_ELF}")
    add_test(NAME dmac_reset COMMAND vitasx2_dmac_reset_tests "${HOMEBREW_ELF}")
    add_test(NAME sif_rpc_init COMMAND vitasx2_sif_rpc_tests "${HOMEBREW_ELF}")
    add_test(NAME dmac_interrupts COMMAND vitasx2_dmac_tests "${HOMEBREW_ELF}")
    add_test(NAME sif0_dma COMMAND vitasx2_sif0_tests "${HOMEBREW_ELF}")
    add_test(NAME osd_config COMMAND vitasx2_osd_tests "${HOMEBREW_ELF}")
    add_test(NAME thread_scheduler COMMAND vitasx2_thread_tests "${HOMEBREW_ELF}")
    add_test(NAME semaphores COMMAND vitasx2_semaphore_tests "${HOMEBREW_ELF}")
    add_test(NAME intc_handlers COMMAND vitasx2_intc_list_tests "${HOMEBREW_ELF}")
    add_test(NAME intc12_dispatch COMMAND vitasx2_intc12_tests "${HOMEBREW_ELF}")
    add_test(NAME syscall_dispatch COMMAND vitasx2_dispatch_tests "${HOMEBREW_ELF}")
    add_test(NAME ee_timers COMMAND vitasx2_timer_tests "${HOMEBREW_ELF}")
    add_test(NAME bootstrap_kernel COMMAND vitasx2_bootstrap_tests "${CMAKE_BINARY_DIR}/bootstrap-test.elf" "${HOMEBREW_ELF}")
    add_test(NAME ee_elf_profile COMMAND vitasx2_ee_elf_tests "${HOMEBREW_ELF}" "${CMAKE_BINARY_DIR}/ee-elf-file-test")
    add_test(NAME qualification_trace COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/test_qualification.py" --host "$<TARGET_FILE:vitasx2_host>" --elf "${HOMEBREW_ELF}")
    add_test(NAME compiled_homebrew COMMAND vitasx2_host --homebrew-check "${HOMEBREW_ELF}" "${CMAKE_BINARY_DIR}/homebrew.ppm")
    add_test(NAME graphics_elf_file_io COMMAND vitasx2_graphics_elf_tests "${HOMEBREW_ELF}" "${CMAKE_BINARY_DIR}/graphics-file-test")
    set_tests_properties(dmac_reset sif_rpc_init ee_ram_aliases sif1_dma sif_registers dmac_interrupts sif0_dma osd_config thread_scheduler semaphores intc_handlers intc12_dispatch syscall_dispatch ee_timers bootstrap_kernel ee_elf_profile qualification_trace compiled_homebrew graphics_elf_file_io PROPERTIES LABELS "integration;homebrew")
  endif()
  add_test(NAME ee_selftest COMMAND vitasx2_host --selftest)
  add_test(NAME benchmark COMMAND vitasx2_host --benchmark)
  add_test(NAME iop_elf_smoke COMMAND vitasx2_host --iop-elf-check "${CMAKE_BINARY_DIR}/iop_smoke.elf")
  add_test(NAME iop_elf_file_io COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/test_iop_elf_files.py"
    --runner "$<TARGET_FILE:vitasx2_iop_elf_file_tests>" --host "$<TARGET_FILE:vitasx2_host>" --elf "${CMAKE_BINARY_DIR}/iop_smoke.elf")
  add_test(NAME iop_local_smoke COMMAND vitasx2_host --iop-local-smoke)
  add_test(NAME iop_merge_smoke COMMAND vitasx2_host --iop-merge-smoke)
  add_test(NAME iop_selftest COMMAND vitasx2_host --iop-selftest)
  add_test(NAME gif_dma_selftest COMMAND vitasx2_host --gif-dma-selftest)
  add_test(NAME gif_textured_triangle_smoke COMMAND vitasx2_host --gif-textured-triangle-smoke)
  add_test(NAME gif_textured_line_smoke COMMAND vitasx2_host --gif-textured-line-smoke)
  add_test(NAME gif_frame24_smoke COMMAND vitasx2_host --gif-frame24-smoke)
  add_test(NAME gif_frame24_selftest COMMAND vitasx2_host --gif-frame24-selftest)
  add_test(NAME gif_copy24_smoke COMMAND vitasx2_host --gif-copy24-smoke)
  add_test(NAME gif_image24_smoke COMMAND vitasx2_host --gif-image24-smoke)
  add_test(NAME gif_texa_smoke COMMAND vitasx2_host --gif-texa-smoke)
  add_test(NAME gif_direction_smoke COMMAND vitasx2_host --gif-direction-smoke)
  add_test(NAME gif_copy_smoke COMMAND vitasx2_host --gif-copy-smoke)
  add_test(NAME gif_prmode_smoke COMMAND vitasx2_host --gif-prmode-smoke)
  add_test(NAME gif_scanmask_smoke COMMAND vitasx2_host --gif-scanmask-smoke)
  add_test(NAME gif_xyzf_smoke COMMAND vitasx2_host --gif-xyzf-smoke)
  add_test(NAME gif_fog_smoke COMMAND vitasx2_host --gif-fog-smoke)
  add_test(NAME gif_size_smoke COMMAND vitasx2_host --gif-size-smoke)
  add_test(NAME gif_filter_smoke COMMAND vitasx2_host --gif-filter-smoke)
  add_test(NAME gif_uv_smoke COMMAND vitasx2_host --gif-uv-smoke)
  add_test(NAME gif_address_smoke COMMAND vitasx2_host --gif-address-smoke)
  add_test(NAME gif_tfx_smoke COMMAND vitasx2_host --gif-tfx-smoke)
  add_test(NAME gif_texture_smoke COMMAND vitasx2_host --gif-texture-smoke)
  add_test(NAME gif_depth_smoke COMMAND vitasx2_host --gif-depth-smoke)
  add_test(NAME gif_destination_alpha_smoke COMMAND vitasx2_host --gif-destination-alpha-smoke)
  add_test(NAME gif_alpha_test_smoke COMMAND vitasx2_host --gif-alpha-test-smoke)
  add_test(NAME gif_blend_smoke COMMAND vitasx2_host --gif-blend-smoke)
  add_test(NAME gif_line_smoke COMMAND vitasx2_host --gif-line-smoke)
  add_test(NAME gif_adc_smoke COMMAND vitasx2_host --gif-adc-smoke)
  add_test(NAME gif_strip_fan_smoke COMMAND vitasx2_host --gif-strip-fan-smoke)
  add_test(NAME gif_gouraud_smoke COMMAND vitasx2_host --gif-gouraud-smoke)
  add_test(NAME gif_triangle_smoke COMMAND vitasx2_host --gif-triangle-smoke)
  add_test(NAME gif_callret_smoke COMMAND vitasx2_host --gif-callret-smoke)
  add_test(NAME gif_chain_smoke COMMAND vitasx2_host --gif-chain-smoke)
  add_test(NAME gif_dma_smoke COMMAND vitasx2_host --gif-dma-smoke)
  add_test(NAME gif_selftest COMMAND vitasx2_host --gif-selftest)
  add_test(NAME gif_reglist_smoke COMMAND vitasx2_host --gif-reglist-smoke)
  add_test(NAME gif_packed_smoke COMMAND vitasx2_host --gif-packed-smoke)
  add_test(NAME gif_smoke COMMAND vitasx2_host --gif-smoke)
  add_test(NAME sif_selftest COMMAND vitasx2_host --sif-selftest)
  add_test(NAME sif_smoke COMMAND vitasx2_host --sif-smoke)
  add_test(NAME sif_runner_smoke COMMAND vitasx2_host --sif-runner-smoke)
  add_test(NAME sif_irq_smoke COMMAND vitasx2_host --sif-irq-smoke)
  add_test(NAME iop_smoke COMMAND vitasx2_host --iop-smoke)
  add_test(NAME iop_system_smoke COMMAND vitasx2_host --iop-system-smoke)
  add_test(NAME iop_interrupt_smoke COMMAND vitasx2_host --iop-interrupt-smoke)
  add_test(NAME iop_boot_smoke COMMAND vitasx2_host --iop-boot-smoke)
  add_test(NAME iop_boot_file COMMAND vitasx2_host --iop-boot-file-check "${CMAKE_BINARY_DIR}/iop_boot.rom")
  add_test(NAME iop_rom_file_io COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/test_rom_files.py"
    --runner "$<TARGET_FILE:vitasx2_iop_rom_file_tests>" --host "$<TARGET_FILE:vitasx2_host>" --rom "${CMAKE_BINARY_DIR}/iop_boot.rom" --iop)
  add_test(NAME boot_rom COMMAND vitasx2_host --boot-smoke)
  add_test(NAME boot_file COMMAND vitasx2_host --boot-file-check "${CMAKE_BINARY_DIR}/boot.rom")
  add_test(NAME rom_file_io COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/test_rom_files.py"
    --runner "$<TARGET_FILE:vitasx2_rom_file_tests>" --host "$<TARGET_FILE:vitasx2_host>" --rom "${CMAKE_BINARY_DIR}/boot.rom")
  add_test(NAME smoke_elf COMMAND vitasx2_host --smoke-check "${CMAKE_BINARY_DIR}/smoke.elf")
  add_test(NAME extended_elf COMMAND vitasx2_host --extended-check "${CMAKE_BINARY_DIR}/extended.elf")
  add_test(NAME system_elf COMMAND vitasx2_host --system-check "${CMAKE_BINARY_DIR}/system.elf")
  add_test(NAME packed_elf COMMAND vitasx2_host --packed-check "${CMAKE_BINARY_DIR}/packed.elf")
  add_test(NAME accumulator_elf COMMAND vitasx2_host --accumulator-check "${CMAKE_BINARY_DIR}/accumulator.elf")
  add_test(NAME cop1_elf COMMAND vitasx2_host --cop1-check "${CMAKE_BINARY_DIR}/cop1.elf")
  add_test(NAME convert_elf COMMAND vitasx2_host --convert-check "${CMAKE_BINARY_DIR}/convert.elf")
  add_test(NAME arithmetic_elf COMMAND vitasx2_host --arithmetic-check "${CMAKE_BINARY_DIR}/arithmetic.elf")
  add_test(NAME divide_unit_elf COMMAND vitasx2_host --divide-unit-check "${CMAKE_BINARY_DIR}/divide_unit.elf")
  add_test(NAME composed_elf COMMAND vitasx2_host --composed-check "${CMAKE_BINARY_DIR}/composed.elf")
  add_test(NAME horizontal_elf COMMAND vitasx2_host --horizontal-check "${CMAKE_BINARY_DIR}/horizontal.elf")
  add_test(NAME word_mac_elf COMMAND vitasx2_host --word-mac-check "${CMAKE_BINARY_DIR}/word_mac.elf")
  add_test(NAME rom_vector_elf COMMAND vitasx2_host --rom-vector-check "${CMAKE_BINARY_DIR}/rom_vector.elf")
  add_test(NAME control_elf COMMAND vitasx2_host --control-check "${CMAKE_BINARY_DIR}/control.elf")
  add_test(NAME intc_elf COMMAND vitasx2_host --intc-check "${CMAKE_BINARY_DIR}/intc.elf")
  add_test(NAME interrupt_elf COMMAND vitasx2_host --interrupt-check "${CMAKE_BINARY_DIR}/interrupt.elf")
  add_test(NAME intc_lanes_elf COMMAND vitasx2_host --intc-lanes-check "${CMAKE_BINARY_DIR}/intc_lanes.elf")
endif()
