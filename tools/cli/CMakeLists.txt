# tools/cli - the P4-8 av1_gpu_cli (y4m in -> .obu / .ivf out) over the
# Av1GpuEnc C ABI. The library split (av1_cli) lets the unit tests drive the
# exact CLI entry point (cli::cliMain) without spawning a process.
add_library(av1_cli STATIC y4m_reader.cpp ivf_writer.cpp cli_main.cpp)
target_include_directories(av1_cli PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(av1_cli PUBLIC av1_api)

add_executable(av1_gpu_cli main.cpp)
target_link_libraries(av1_gpu_cli PRIVATE av1_cli)

add_executable(av1_cli_tests tests/test_harness.cpp tests/test_cli.cpp)
target_include_directories(av1_cli_tests PRIVATE ${PROJECT_SOURCE_DIR}/third_party/doctest)
target_compile_definitions(av1_cli_tests PRIVATE REPO_ROOT="${CMAKE_SOURCE_DIR}")
target_link_libraries(av1_cli_tests PRIVATE av1_cli)
av1_cuda_test(cli av1_cli_tests)
