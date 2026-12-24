add_library(av1_rdo STATIC rate_est.cpp mode_config.cpp md_slices.cpp md_slices2.cpp md_inject.cpp full_loop.cpp inter_ctx.cpp inter_cost.cpp inter_search.cpp rd_cost.cpp md_shells.cpp md_config.cpp sig_deriv.cpp)
target_include_directories(av1_rdo PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
# P2-8: the refinement drivers reach the landed l5 search kernels
# (obmcFullPixelSearch / findBestObmcSubPixelTreeUp / warpedMotionParameters)
# and the landed l17 prediction/wedge/curvfit helpers. av1_motion links only
# av1_core+av1_gpurt and av1_inter only av1_core+av1_convolve, so no cycle;
# l6_pipeline's public link graph transitively carries both.
target_link_libraries(av1_rdo PUBLIC av1_core av1_transforms av1_motion av1_inter)

add_executable(av1_l16_rdo_tests tests/test_harness.cpp tests/test_rate_est.cpp tests/test_mode_config.cpp tests/test_md_slices.cpp tests/test_md_slices2.cpp tests/test_md_inject.cpp tests/test_full_loop.cpp tests/test_rdo_golden.cpp tests/test_inter_ctx.cpp tests/test_inter_search.cpp tests/test_p3_1_full_cost.cpp tests/test_p3_7b_mode_cfg.cpp tests/test_md_shells.cpp tests/test_md_config.cpp tests/test_sig_deriv.cpp tests/test_cdef_recon.cpp tests/test_cdef_search_controls.cpp tests/test_me_qindex.cpp tests/test_palette_cdf.cpp tests/test_stats_y_mode.cpp tests/test_sum_intra_stats.cpp tests/test_update_part_stats.cpp tests/test_pred_cdf_family.cpp tests/test_update_stats.cpp tests/test_md_partition_pd0.cpp)
target_include_directories(av1_l16_rdo_tests PRIVATE ${PROJECT_SOURCE_DIR}/third_party/doctest)
target_compile_definitions(av1_l16_rdo_tests PRIVATE REPO_ROOT="${CMAKE_SOURCE_DIR}")
target_link_libraries(av1_l16_rdo_tests PRIVATE av1_rdo)
av1_cuda_test(l16_rdo av1_l16_rdo_tests)
