add_library(av1_filters STATIC filters.cpp cdef.cpp restoration.cpp restoration_pick.cpp grain.cpp
                               deblock_driver.cpp deblock_hbd.cpp cdef_driver.cpp super_res.cpp
                               corner_match.cpp corner_detect.cpp fast9_detect.cpp dlf_process.cpp rest_process.cpp)
target_include_directories(av1_filters PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(av1_filters PUBLIC av1_core av1_convolve)

add_executable(av1_l10_filters_tests tests/test_harness.cpp tests/test_filters.cpp tests/test_cdef.cpp
                                     tests/test_cdef2.cpp tests/test_restoration.cpp tests/test_cdef3.cpp
                                     tests/test_grain.cpp tests/test_deblock_driver.cpp
                                     tests/test_deblock_hbd.cpp tests/test_deblock_walls.cpp
                                     tests/test_restoration_pick.cpp tests/test_restoration_hbd.cpp
                                     tests/test_restoration_savers.cpp
                                     tests/test_grain_hbd.cpp tests/test_cdef_driver.cpp
                                     tests/test_filters_golden.cpp tests/test_super_res.cpp
                                   tests/test_corner_match.cpp tests/test_cdef_process.cpp
                                   tests/test_dlf_process.cpp tests/test_rest_process.cpp tests/test_p5_3f_junction.cpp
                                    tests/test_fast9.cpp)
target_include_directories(av1_l10_filters_tests PRIVATE ${PROJECT_SOURCE_DIR}/third_party/doctest)
target_compile_definitions(av1_l10_filters_tests PRIVATE REPO_ROOT="${CMAKE_SOURCE_DIR}")
target_link_libraries(av1_l10_filters_tests PRIVATE av1_filters)
av1_cuda_test(l10_filters av1_l10_filters_tests)