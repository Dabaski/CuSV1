add_library(av1_entropy STATIC entropy.cpp inter_symbols.cpp header_symbols.cpp leaf_symbols.cpp emission_drivers.cpp atomic_spans.cpp emission_atomic.cpp)
target_include_directories(av1_entropy PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(av1_l7_entropy_tests tests/test_harness.cpp tests/test_entropy.cpp
               tests/test_inter_symbols.cpp tests/test_header_symbols.cpp
               tests/test_p4_2_level.cpp
               tests/test_p4_5_cdf_defaults.cpp tests/test_leaf_symbols.cpp
               tests/test_emission_drivers.cpp tests/test_atomic_spans.cpp
               tests/test_emission_atomic.cpp)
target_include_directories(av1_l7_entropy_tests PRIVATE ${PROJECT_SOURCE_DIR}/third_party/doctest)
target_compile_definitions(av1_l7_entropy_tests PRIVATE REPO_ROOT="${CMAKE_SOURCE_DIR}")
target_link_libraries(av1_l7_entropy_tests PRIVATE av1_entropy av1_pixels av1_transforms)
av1_cuda_test(l7_entropy av1_l7_entropy_tests)
