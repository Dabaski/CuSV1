# tools/bench - console benchmark tool.
# Measurement only; links the av1 libraries from the main build tree.
# av1_bench_verify is a minimal CTest wrapper that runs the benchmark and
# requires exit 0, no VERIFY FAILED, and 10 verified GPU composite cases
# (or the explicit no-CUDA-device SKIP on CPU-only runners).
add_executable(av1_bench bench.cpp)
target_include_directories(av1_bench PRIVATE
  ${PROJECT_SOURCE_DIR}/src/l0_core
  ${PROJECT_SOURCE_DIR}/src/l1_pixels
  ${PROJECT_SOURCE_DIR}/src/l2_gpurt
  ${PROJECT_SOURCE_DIR}/src/l3_transforms
  ${PROJECT_SOURCE_DIR}/src/l4_intra
  ${PROJECT_SOURCE_DIR}/src/l5_motion
  ${PROJECT_SOURCE_DIR}/src/l6_pipeline)
target_link_libraries(av1_bench PRIVATE
  av1_pipeline av1_intra av1_transforms av1_motion av1_gpurt)

add_executable(av1_gpu64_bench gpu64_bench.cpp)
target_include_directories(av1_gpu64_bench PRIVATE
  ${PROJECT_SOURCE_DIR}/src/l0_core
  ${PROJECT_SOURCE_DIR}/src/l1_pixels
  ${PROJECT_SOURCE_DIR}/src/l2_gpurt
  ${PROJECT_SOURCE_DIR}/src/l3_transforms
  ${PROJECT_SOURCE_DIR}/src/l4_intra
  ${PROJECT_SOURCE_DIR}/src/l5_motion
  ${PROJECT_SOURCE_DIR}/src/l6_pipeline)
target_link_libraries(av1_gpu64_bench PRIVATE
  av1_pipeline av1_intra av1_transforms av1_motion av1_gpurt)

add_executable(av1_gpu_c2_profile gpu_c2_profile.cpp)
target_include_directories(av1_gpu_c2_profile PRIVATE
  ${PROJECT_SOURCE_DIR}/src/l0_core
  ${PROJECT_SOURCE_DIR}/src/l1_pixels
  ${PROJECT_SOURCE_DIR}/src/l2_gpurt
  ${PROJECT_SOURCE_DIR}/src/l3_transforms
  ${PROJECT_SOURCE_DIR}/src/l4_intra
  ${PROJECT_SOURCE_DIR}/src/l5_motion
  ${PROJECT_SOURCE_DIR}/src/l6_pipeline)
target_link_libraries(av1_gpu_c2_profile PRIVATE
  av1_pipeline av1_intra av1_transforms av1_motion av1_gpurt)

add_executable(av1_ptxas_report ptxas_report.cpp)
target_include_directories(av1_ptxas_report PRIVATE
  ${PROJECT_SOURCE_DIR}/src/l0_core
  ${PROJECT_SOURCE_DIR}/src/l1_pixels
  ${PROJECT_SOURCE_DIR}/src/l2_gpurt
  ${PROJECT_SOURCE_DIR}/src/l3_transforms
  ${PROJECT_SOURCE_DIR}/src/l4_intra
  ${PROJECT_SOURCE_DIR}/src/l5_motion
  ${PROJECT_SOURCE_DIR}/src/l6_pipeline)
target_link_libraries(av1_ptxas_report PRIVATE
  av1_pipeline av1_intra av1_transforms av1_motion av1_gpurt)

if(BUILD_TESTING AND WIN32)
  find_program(AV1_BENCH_VERIFY_POWERSHELL NAMES powershell pwsh)
  if(AV1_BENCH_VERIFY_POWERSHELL)
    add_test(NAME av1_bench_verify
      COMMAND ${AV1_BENCH_VERIFY_POWERSHELL} -NoProfile -ExecutionPolicy Bypass
              -File ${CMAKE_CURRENT_SOURCE_DIR}/verify_bench.ps1
              -BenchExe $<TARGET_FILE:av1_bench>
              -LogPath ${CMAKE_BINARY_DIR}/bench_verify.log)
    set_tests_properties(av1_bench_verify PROPERTIES TIMEOUT 600)
    if(CUDAToolkit_FOUND AND DEFINED CUDAToolkit_BIN_DIR)
      set_tests_properties(av1_bench_verify PROPERTIES ENVIRONMENT_MODIFICATION
        "PATH=path_list_prepend:${CUDAToolkit_BIN_DIR}")
    endif()
  endif()
endif()
