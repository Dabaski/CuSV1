cmake_minimum_required(VERSION 3.22)
project(av1_gpu_pascal LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
  add_compile_options(/W4 /WX /permissive- /EHsc)
endif()

# ASan (cp5 robustness): build with AddressSanitizer enabled. MSVC uses
# /fsanitize=address (VS 2019 16.9+); GCC/Clang use -fsanitize=address.
# Off by default - the Release suite is not built with ASan.
option(AV1_ASAN "Build with AddressSanitizer (MSVC /fsanitize=address)" OFF)
option(AV1_ENABLE_GPU_64X64 "Include the experimental 64x64 monochrome all-intra GPU path" OFF)
if(AV1_ASAN)
  if(MSVC)
    # MSVC AddressSanitizer requires /Zi (debug info) for symbolization.
    # The link option is unrecognized by MSVC link (LNK4044) - the runtime
    # is pulled in via the compile flag, so no link option is needed.
    add_compile_options(/Zi /fsanitize=address)
    add_link_options()
  else()
    add_compile_options(-fsanitize=address -fno-omit-frame-pointer -g)
    add_link_options(-fsanitize=address)
  endif()
endif()

include(CTest)
find_package(CUDAToolkit QUIET)
function(av1_cuda_test name target)
  add_test(NAME ${name} COMMAND ${target})
  if(CUDAToolkit_FOUND AND DEFINED CUDAToolkit_BIN_DIR)
    set_tests_properties(${name} PROPERTIES ENVIRONMENT_MODIFICATION
      "PATH=path_list_prepend:${CUDAToolkit_BIN_DIR}")
  endif()
endfunction()
if(BUILD_TESTING)
  add_subdirectory(src/l0_core)
  add_subdirectory(src/l1_pixels)
  add_subdirectory(src/l2_gpurt)
  add_subdirectory(src/l3_transforms)
  add_subdirectory(src/l4_intra)
  add_subdirectory(src/l5_motion)
  add_subdirectory(src/l7_entropy)
  add_subdirectory(src/l8_bitstream)
  add_subdirectory(src/l6_pipeline)
  add_subdirectory(src/l9_analysis)
  add_subdirectory(src/l10_filters)
  add_subdirectory(src/l11_resize)
  add_subdirectory(src/l12_convolve)
  add_subdirectory(src/l13_palette)
  add_subdirectory(src/l14_utility)
  add_subdirectory(src/l15_rc)
  add_subdirectory(src/l16_rdo)
  add_subdirectory(src/l17_inter)
add_subdirectory(src/l18_picmgmt)
add_subdirectory(src/l19_encoder)
add_subdirectory(src/l20_api)
add_subdirectory(tools/cli)

# Optional FATE regression harness (separate from AV1 specification
# conformance and from the default suite). Register only when explicitly
# enabled; samples are cached outside git and FFmpeg is the rebuilt sibling.
option(AV1_ENABLE_FATE "Register the optional FATE regression harness with CTest" OFF)
set(AV1_FATE_CACHE_DIR "build/fate_cache" CACHE STRING "FATE sample scratch cache")
set(AV1_FATE_OUT_DIR "build/fate_results" CACHE STRING "FATE output directory")
set(AV1_FATE_FFMPEG_ENCODE "" CACHE FILEPATH "FFmpeg executable rebuilt with av1_gpu")
set(AV1_FATE_FFMPEG_DECODE "" CACHE FILEPATH "FFmpeg executable used for decode/probe")
set(AV1_FATE_FFPROBE "" CACHE FILEPATH "ffprobe executable")
set(AV1_FATE_EXTRA_ARGS "" CACHE STRING "Extra semicolon-separated arguments for run_fate_matrix.ps1")
if(AV1_ENABLE_FATE)
  find_program(AV1_FATE_POWERSHELL NAMES powershell pwsh)
  if(NOT AV1_FATE_POWERSHELL)
    message(FATAL_ERROR "AV1_ENABLE_FATE requires powershell or pwsh")
  endif()
  set(_av1_fate_cmd -NoProfile -ExecutionPolicy Bypass -File "${CMAKE_SOURCE_DIR}/tools/fate/run_fate_matrix.ps1"
      -CacheDir "${AV1_FATE_CACHE_DIR}" -OutDir "${AV1_FATE_OUT_DIR}")
  if(AV1_FATE_FFMPEG_ENCODE)
    list(APPEND _av1_fate_cmd -FfmpegEncode "${AV1_FATE_FFMPEG_ENCODE}")
  endif()
  if(AV1_FATE_FFMPEG_DECODE)
    list(APPEND _av1_fate_cmd -FfmpegDecode "${AV1_FATE_FFMPEG_DECODE}")
  endif()
  if(AV1_FATE_FFPROBE)
    list(APPEND _av1_fate_cmd -Ffprobe "${AV1_FATE_FFPROBE}")
  endif()
  if(AV1_FATE_EXTRA_ARGS)
    list(APPEND _av1_fate_cmd ${AV1_FATE_EXTRA_ARGS})
  endif()
  add_test(NAME fate_regression COMMAND ${AV1_FATE_POWERSHELL} ${_av1_fate_cmd})
  set_tests_properties(fate_regression PROPERTIES LABELS "fate_regression" TIMEOUT 1800)
endif()
endif()

# benchmark tool: own target, not a ctest (tools/bench/README notes inside
# AGENTS.md). Built alongside the libs; run its exe manually.
add_subdirectory(tools/bench)

# configuration-matrix benchmark tool: own target, not a ctest (same class as
# tools/bench). Built alongside the libs; run its exe manually.
add_subdirectory(tools/bench_matrix)

# committed golden-gate infrastructure - regenerates
# expected_primitives.txt; see tools/golden_gen/README.md
add_subdirectory(tools/golden_gen)

# ---------------------------------------------------------------------------
# Checkpoint 6 packaging (P6): install the CLI, the static libraries and the
# public C ABI header tree. install() rules do not affect cmake --build or
# ctest; the targets are defined in the default (BUILD_TESTING=ON) build, so
# the rules are guarded to match. The version surface is av1_gpu_cli
# --version (CUSV1_VERSION_* in cusv1/av1_gpu_enc.h). The hosted CI workflow
# is .github/workflows/windows-ci.yml (CUDA toolkit installed; nvcuda.dll
# delay-loaded so CPU runners skip GPU tests). A basic ZIP CPack package is
# configured below.
# ---------------------------------------------------------------------------
if(BUILD_TESTING)
  set(AV1_CUSV1_INSTALL_LIBS
    av1_convolve av1_gpurt av1_filters av1_resize av1_palette av1_utility
    av1_rc av1_rdo av1_inter av1_picmgmt av1_encoder av1_api av1_transforms
    av1_intra av1_motion av1_pipeline av1_entropy av1_bitstream av1_analysis)
  install(TARGETS ${AV1_CUSV1_INSTALL_LIBS} ARCHIVE DESTINATION lib)
  install(TARGETS av1_gpu_cli RUNTIME DESTINATION bin)
  install(DIRECTORY src/l20_api/include/cusv1 DESTINATION include)
endif()

# Basic release packaging (checkpoint 6): ZIP containing bin/, lib/ and include/
# from the install rules above. Version is read from the public C ABI header.
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/src/l20_api/include/cusv1/av1_gpu_enc.h"
     AV1_VERSION_LINE REGEX "^#define CUSV1_VERSION_STRING ")
if(AV1_VERSION_LINE MATCHES "CUSV1_VERSION_STRING +\"([^\"]+)\"")
  set(AV1_PACKAGE_VERSION "${CMAKE_MATCH_1}")
else()
  set(AV1_PACKAGE_VERSION "0.0.0")
endif()
set(CPACK_GENERATOR "ZIP")
set(CPACK_PACKAGE_NAME "CuSV1")
set(CPACK_PACKAGE_VENDOR "CuSV1")
set(CPACK_PACKAGE_VERSION "${AV1_PACKAGE_VERSION}")
set(CPACK_PACKAGE_FILE_NAME "CuSV1-${AV1_PACKAGE_VERSION}-win64")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "CuSV1 AV1 encoder")
set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY ON)
include(CPack)
