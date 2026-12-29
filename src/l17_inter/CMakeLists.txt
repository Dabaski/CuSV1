add_library(av1_inter STATIC inter_prediction.cpp warped_motion.cpp ransac.cpp blend.cpp enc_prediction.cpp l17_inter_cost.cpp)
target_include_directories(av1_inter PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(av1_inter PUBLIC av1_core av1_convolve)

add_executable(av1_l17_inter_tests tests/test_harness.cpp tests/test_inter.cpp tests/test_warped_motion.cpp
                                tests/test_ransac.cpp tests/test_blend.cpp tests/test_enc_prediction.cpp
                                tests/test_inter_golden.cpp tests/test_p2_8_helpers.cpp
                                tests/test_p2_9_model_rd.cpp tests/test_p2_9_dispatcher.cpp
                                tests/test_p2_9c_global_mv.cpp
                                tests/test_p2_12c_mask_golden.cpp
                                tests/test_p2_12c_wedge_golden.cpp
                                tests/test_p2_14b_gm_cost.cpp)
target_include_directories(av1_l17_inter_tests PRIVATE ${PROJECT_SOURCE_DIR}/third_party/doctest)
target_compile_definitions(av1_l17_inter_tests PRIVATE REPO_ROOT="${CMAKE_SOURCE_DIR}")
target_link_libraries(av1_l17_inter_tests PRIVATE av1_inter)
av1_cuda_test(l17_inter av1_l17_inter_tests)
