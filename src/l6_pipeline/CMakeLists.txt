add_library(av1_pipeline STATIC pipeline.cpp gm_warp_window.cpp gpu_intra64.cpp inter_emission.cpp picops.cpp src_ops.cpp coding_loop_helpers.cpp pd_helpers.cpp pd_driver.cpp pd_pred_struct.cpp md_core.cpp md_cfl.cpp md_partition.cpp full_mode_decision.cpp coding_loop_driver.cpp inter_rate_bridge.cpp inter_grid_ctx.cpp inter_decision.cpp global_me.cpp rd_dist.cpp deblock_apply.cpp cdef_apply.cpp restoration_emission.cpp)
if(AV1_ENABLE_GPU_64X64)
  target_compile_definitions(av1_pipeline PRIVATE AV1_ENABLE_GPU_64X64=1)
endif()
target_include_directories(av1_pipeline PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
# av1_rc joins under the LR3 court-order precedent (one line): the A6C
# lambda chain consumes l15's dcQuantQtx/acQuantQtx registry. av1_utility
# joins for the same reason: setup_mds reads the l14 geom table's d1/ns
# depth offsets (get_blk_geom_mds, the scs->blk_geom_mds surface).
target_link_libraries(av1_pipeline PUBLIC av1_pixels av1_transforms av1_intra av1_motion av1_entropy av1_rdo av1_analysis av1_rc av1_utility av1_filters)

add_executable(av1_l6_pipeline_tests tests/test_harness.cpp tests/test_pipeline.cpp
                                 tests/test_intra_fast_cost_golden.cpp
                                 tests/test_intra_prediction_cs4_golden.cpp
                                 tests/test_intra_stage_cs4_golden.cpp
                                 tests/test_fs3_emission.cpp tests/test_picops.cpp
                                 tests/test_src_ops.cpp tests/test_coding_loop_helpers.cpp
                                 tests/test_pd_helpers.cpp tests/test_md_core.cpp
                                 tests/test_coding_loop_driver.cpp
                                 tests/test_md_core_golden.cpp
                                 tests/test_coding_loop_golden.cpp
                                 tests/test_md_subpel_tree.cpp tests/test_p2_10_decision.cpp
                                 tests/test_p2_10b_search_emission.cpp
                                 tests/test_p2_11_grid_decision.cpp
                                 tests/test_p2_12_compound.cpp
                                 tests/test_p2_12c_rate_bridge.cpp
                                 tests/test_p2_13_motion_mode.cpp
                                 tests/test_p2_14a_gm.cpp tests/test_global_me.cpp
                                 tests/test_gm_pre_processor.cpp
                                 tests/test_p2_14b_gm_rot.cpp
                                 tests/test_p2_15_ifs.cpp
                                 tests/test_p2_15_ii.cpp
   tests/test_p3_2_rd_dist.cpp
   tests/test_p3_2b_txb.cpp
   tests/test_p3_3_ctxgen.cpp
   tests/test_p3_4_full_loop.cpp
   tests/test_p3_5_full_md.cpp
   tests/test_p3_6_full_tx.cpp
   tests/test_tx_type_search_gates.cpp
   tests/test_dead_gates_settle.cpp
tests/test_p3_7_tx_cdfs.cpp
tests/test_p3_9_partition.cpp
tests/test_p3_9b_partition_tree.cpp
tests/test_p3_9c_init_sb_data.cpp
tests/test_intra_txs.cpp
tests/test_cfl_prediction.cpp
tests/test_full_loop_cfl_wiring.cpp
tests/test_p4_3_keyframe_grid.cpp
    tests/test_p4_6_rps.cpp
    tests/test_p4_6_f1_rps.cpp
    tests/test_p4_4_tiles.cpp
    tests/test_p4_9_lossless.cpp tests/test_p4_10_hbd.cpp
    tests/test_uv_mode_search.cpp
                                 tests/test_p5_3_deblock_apply.cpp tests/test_p5_cdef_apply.cpp
                                 tests/test_restoration_emission.cpp tests/test_restoration_wiring.cpp tests/test_inter_restoration.cpp tests/test_md_encode_block.cpp)
target_sources(av1_l6_pipeline_tests PRIVATE tests/test_chroma_complexity_check.cpp)
target_sources(av1_l6_pipeline_tests PRIVATE tests/test_lpd1_tx_skip.cpp)
target_sources(av1_l6_pipeline_tests PRIVATE tests/test_non_norm_txs.cpp)
target_sources(av1_l6_pipeline_tests PRIVATE tests/test_lpd0_cost.cpp)

target_sources(av1_l6_pipeline_tests PRIVATE tests/test_pd1_tx_exec.cpp)

target_sources(av1_l6_pipeline_tests PRIVATE tests/test_chroma_complexity_check_light_pd1.cpp)
target_sources(av1_l6_pipeline_tests PRIVATE tests/test_chroma_light_pd1.cpp)
target_sources(av1_l6_pipeline_tests PRIVATE tests/test_best_me.cpp)
target_sources(av1_l6_pipeline_tests PRIVATE tests/test_lpd1_mds0_bypass.cpp)
target_sources(av1_l6_pipeline_tests PRIVATE tests/test_gm_detect_half.cpp)
target_sources(av1_l6_pipeline_tests PRIVATE tests/test_correspondence_from_corners.cpp)
target_sources(av1_l6_pipeline_tests PRIVATE tests/test_corners_wiring.cpp)
target_include_directories(av1_l6_pipeline_tests PRIVATE ${PROJECT_SOURCE_DIR}/third_party/doctest)
target_compile_definitions(av1_l6_pipeline_tests PRIVATE REPO_ROOT="${CMAKE_SOURCE_DIR}")
target_link_libraries(av1_l6_pipeline_tests PRIVATE av1_pipeline)
av1_cuda_test(pipeline av1_l6_pipeline_tests)
