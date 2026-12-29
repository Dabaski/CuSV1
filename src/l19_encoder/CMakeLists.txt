# l19_encoder - the wiring seam above every layer (Option 1/B, ratified 2026-12-10).
# The minimal encoder top level that composes l6_pipeline's coding-loop walls with the
# l17_inter / l3 / l12 backends. Downward-only: it uses l6 + l17, never the reverse -
# the single place that binds them (l6 and l17 stay disjoint, as the layering intends).
# Hosts the three wall-backends + the assemble-and-emit path (the M1 spine).
# M1-a4b: forced_inter_driver.cpp adds the first 2-frame stream; av1_bitstream joins
# for the two-frame TU assembly (assembleTwoFrameTUv3).
add_library(av1_encoder STATIC inter_prediction_adapter.cpp transform_adapter.cpp quantize_adapter.cpp forced_inter_driver.cpp)
target_include_directories(av1_encoder PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(av1_encoder PUBLIC av1_pipeline av1_inter av1_convolve av1_transforms av1_bitstream)

add_executable(av1_l19_encoder_tests tests/test_harness.cpp tests/test_inter_predict_adapter.cpp tests/test_inter_predict_adapter_a3.cpp tests/test_transform_adapter.cpp tests/test_quantize_adapter.cpp tests/test_inter_coding_loop.cpp tests/test_forced_inter_driver.cpp tests/test_p2_12_compound_artifact.cpp tests/test_p2_13_obmc_artifact.cpp tests/test_p2_13b_warped_artifact.cpp tests/test_p2_14a_gm_artifact.cpp tests/test_p2_14b_gm_rot_artifact.cpp tests/test_p2_15_ifs_artifact.cpp tests/test_p2_15b_ii_artifact.cpp tests/test_p4_6_f1_artifact.cpp tests/test_restore_low_delay.cpp)
target_include_directories(av1_l19_encoder_tests PRIVATE ${PROJECT_SOURCE_DIR}/third_party/doctest)
target_compile_definitions(av1_l19_encoder_tests PRIVATE REPO_ROOT="${CMAKE_SOURCE_DIR}")
target_link_libraries(av1_l19_encoder_tests PRIVATE av1_encoder)
if(AV1_ASAN AND MSVC)
  # Debug ASan instrumentation expands stack frames for the large 64x64
  # multi-block artifact fixture; keep the test executable's default stack
  # large enough without changing the test assertions.
  target_link_options(av1_l19_encoder_tests PRIVATE /STACK:33554432)
endif()
av1_cuda_test(l19_encoder av1_l19_encoder_tests)
