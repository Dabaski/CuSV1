# tools/cli - the P4-8 av1_gpu_cli (y4m in -> .obu / .ivf out) over the
# Av1GpuEnc C ABI. The library split (av1_cli) lets the unit tests drive the
# exact CLI entry point (cli::cliMain) without spawning a process.
add_library(av1_cli STATIC y4m_reader.cpp ivf_writer.cpp cli_main.cpp)
target_include_directories(av1_cli PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(av1_cli PUBLIC av1_api)

add_executable(av1_gpu_cli main.cpp)
target_link_libraries(av1_gpu_cli PRIVATE av1_cli)
if(AV1_ASAN AND MSVC)
  # Debug ASan instrumentation expands stack frames for the deep multi-tile
  # low-delay P encode path; keep the CLI's default stack large enough.
  target_link_options(av1_gpu_cli PRIVATE /STACK:33554432)
endif()

add_executable(av1_cli_tests tests/test_harness.cpp tests/test_cli.cpp)
target_include_directories(av1_cli_tests PRIVATE ${PROJECT_SOURCE_DIR}/third_party/doctest)
target_compile_definitions(av1_cli_tests PRIVATE REPO_ROOT="${CMAKE_SOURCE_DIR}")
target_link_libraries(av1_cli_tests PRIVATE av1_cli)
if(AV1_ASAN AND MSVC)
  # Debug ASan instrumentation expands stack frames for the deep multi-tile
  # low-delay P encode path; keep the test executable's default stack large
  # enough without changing test assertions (same precedent as l19_encoder).
  target_link_options(av1_cli_tests PRIVATE /STACK:33554432)
endif()
av1_cuda_test(cli av1_cli_tests)

# Optional FFmpeg Phase 1 probe: compile only when an FFmpeg shared build is
# supplied, e.g. -DAV1_FFMPEG_SHARED_DIR=<path>/ffmpeg-...-lgpl-shared-7.1.
if(AV1_FFMPEG_SHARED_DIR)
  add_executable(av1_ffmpeg_hwctx_test tests/ffmpeg_hwctx_test.cpp)
  target_include_directories(av1_ffmpeg_hwctx_test SYSTEM PRIVATE ${AV1_FFMPEG_SHARED_DIR}/include)
  target_link_libraries(av1_ffmpeg_hwctx_test PRIVATE av1_cli ${AV1_FFMPEG_SHARED_DIR}/lib/avutil.lib)
endif()

# FFmpeg integration Phase 0.5 acceptance line (v0): y4m -> .obu/.ivf -> ffmpeg decode,
# exit 0. See tools/ffmpeg_acceptance.ps1. Self-test always runs; the acceptance
# test is SKIP-style when ffmpeg is not on PATH.
find_program(AV1_PWSH_EXECUTABLE NAMES pwsh powershell)
if(AV1_PWSH_EXECUTABLE)
  add_test(NAME ffmpeg_acceptance_selftest
    COMMAND ${AV1_PWSH_EXECUTABLE} -NoProfile -ExecutionPolicy Bypass -File
      ${CMAKE_CURRENT_SOURCE_DIR}/../ffmpeg_acceptance.ps1
      -CliPath $<TARGET_FILE:av1_gpu_cli> -OutDir ${CMAKE_BINARY_DIR}/ffmpeg050
      -SelfTest)
  add_test(NAME ffmpeg_acceptance
    COMMAND ${AV1_PWSH_EXECUTABLE} -NoProfile -ExecutionPolicy Bypass -File
      ${CMAKE_CURRENT_SOURCE_DIR}/../ffmpeg_acceptance.ps1
      -CliPath $<TARGET_FILE:av1_gpu_cli> -OutDir ${CMAKE_BINARY_DIR}/ffmpeg050)
endif()
