cmake_minimum_required(VERSION 3.22)
project(golden_gen C CXX)
set(CMAKE_C_STANDARD 11)

# The verbatim SVT extracts carry inherent compiler warnings (C4244 narrowing
# inside untouched SVT code); when this directory is pulled into the ROOT
# build, the parent's /W4 /WX would fail them. Relax for these targets only:
# appended after the parent's add_compile_options, so /W3 + /WX- win.
if(MSVC)
  add_compile_options(/W3 /WX-)
endif()

# composition.c #includes svt_gen.c (the extracted verbatim TU); each main
# includes composition.c, so the mains are the only translation units.
# l7_ctx_shim.cpp + the l7 entropy.cpp twin are linked in for the TD2
# context-equality gate (SVT-extract-vs-l7 bit-exact assertion in-process).
add_executable(golden_primitives main_primitives.c l7_ctx_shim.cpp
                                 ../../src/l7_entropy/entropy.cpp)
target_include_directories(golden_primitives PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/../../src/l7_entropy)

add_executable(golden_frame main_frame.c)
target_include_directories(golden_frame PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

# G-P4HDR: the P4-1 header-parameterization oracle (main_p4hdr.c includes
# composition.c; its svtd_p4_* walk is the independent spec-order writer for
# the 12 new header cells). stdout = expected_p4hdr.txt, replayed against the
# generic bitstream::assembleStream writer by
# src/l8_bitstream/tests/test_p4_1_header_config.cpp.
add_executable(golden_p4hdr main_p4hdr.c)
target_include_directories(golden_p4hdr PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(golden_p4tile main_p4tile.c)
target_include_directories(golden_p4tile PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

# G-P4LVL: the P4-2 level-derivation oracle (main_p4lvl.c includes
# svt_p4lvl_gen.c: the verbatim SVT does_level_match + set_bitstream_level_tier
# extracts from extract_p4lvl.ps1). stdout = expected_p4lvl.txt, replayed
# against the l7 port by src/l7_entropy/tests/test_p4_2_level.cpp.
add_executable(golden_p4lvl main_p4lvl.c)
target_include_directories(golden_p4lvl PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

# G1: the rate-control arithmetic oracle (main_rc.c includes svt_rc_gen.c,
# the verbatim SVT extracts from extract_rc.ps1). stdout = expected_rc.txt,
# replayed against the port by src/l15_rc/tests/test_rc_golden.cpp.
add_executable(golden_rc main_rc.c)
target_include_directories(golden_rc PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

# G2: the rate-estimation + mode-config independent oracle (md_rate_
# estimation.c + enc_mode_config.c extracts). main_rdo.c is the only TU
# (it #includes svt_rdo_gen.c). /GS- is REQUIRED, not cosmetic: the
# extracted svt_aom_estimate_syntax_rate and
# svt_aom_estimate_coefficients_rate bodies each perform the reference's
# own documented one-int-past stack writes (sign_fac_bits[CFL_JOINT_SIGNS]
# md_rate_estimation.c:205/:206 + br_rate[BR_CDF_SIZE] :554/:557 - each
# cdf carries CDF_SIZE(n) = n+1 entries, so the writer emits n+1 costs).
# The reference build tolerates both (never read back); under MSVC /GS the
# cookie check can fire 0xC0000409 exactly as it did in the port
# transcription (rate_est.cpp NAMED DEVIATION comment) - /GS- makes the
# shim host tolerate them like the reference build does. The emitted
# golden VALUES are unaffected (the overflow cell is never read).
if(MSVC)
  add_executable(golden_rdo main_rdo.c)
  target_compile_options(golden_rdo PRIVATE /GS-)
  target_include_directories(golden_rdo PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
endif()

# G3: the md_core independent oracle (main_mdcore.c includes svt_mdcore_gen.c,
# the verbatim SVT extracts from extract_mdcore.ps1). stdout =
# expected_mdcore.txt, replayed against the port by
# src/l6_pipeline/tests/test_md_core_golden.cpp. /GS- for the same reason as
# golden_rdo (the reference builds tolerate its own one-past writes; the
# extracted bodies are not read back).
if(MSVC)
  add_executable(golden_mdcore main_mdcore.c)
  target_compile_options(golden_mdcore PRIVATE /GS-)
  target_include_directories(golden_mdcore PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
endif()

# G4a: the A3 motion-search independent oracle (main_a3m.c includes
# svt_a3m_gen.c, the verbatim SVT extracts from extract_a3m.ps1). stdout =
# expected_a3m.txt, replayed against the port by
# src/l5_motion/tests/test_motion_golden.cpp.
add_executable(golden_a3m main_a3m.c)
target_include_directories(golden_a3m PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

# G4b: the A3 warp/RANSAC/inter-pure independent oracle (main_a3w.c includes
# svt_a3w_gen.c, the verbatim SVT extracts from extract_a3w.ps1). stdout =
# expected_a3w.txt, replayed against the port by
# src/l17_inter/tests/test_inter_golden.cpp. /GS- per the golden_rdo
# precedent (the extracted bodies are not read back past their own writes).
if(MSVC)
  add_executable(golden_a3w main_a3w.c)
  target_compile_options(golden_a3w PRIVATE /GS-)
  target_include_directories(golden_a3w PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
endif()

# G6b: the A8 deblocking (8-bit) + CDEF kernel oracle (main_a8.c includes
# svt_a8_gen.c, the verbatim SVT extracts from extract_a8.ps1). stdout =
# expected_a8.txt, replayed against the port by
# src/l10_filters/tests/test_filters_golden.cpp.
add_executable(golden_a8 main_a8.c)
target_include_directories(golden_a8 PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
# G-A6min: the minimal A6 block-structure oracle (main_a6min.c includes
# svt_a6min_gen.c, the verbatim block_structures.c/.h extracts from
# extract_a6min.ps1). stdout = expected_a6min.txt, replayed against the port
# by src/l6_pipeline/tests/test_coding_loop_golden.cpp.
add_executable(golden_a6min main_a6min.c)
target_include_directories(golden_a6min PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

# G-A11: the analysis-surface independent oracle (main_a11.c includes
# svt_a11_gen.c, the verbatim SVT extracts from extract_a11.ps1). stdout =
# expected_a11.txt, replayed against the port by
# src/l9_analysis/tests/test_analysis_golden.cpp +
# src/l11_resize/tests/test_resize_golden.cpp.
add_executable(golden_a11 main_a11.c)
target_include_directories(golden_a11 PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

# G-P3RD: the P3-1 full-RD cost oracle (main_p3rd.c includes svt_p3rd_gen.c,
# the verbatim rd_cost.c tx-size-bits + svt_aom_full_cost extracts from
# extract_p3rd.ps1). stdout = expected_p3rd.txt, replayed against the port by
# src/l16_rdo/tests/test_p3_1_full_cost.cpp. Deliberately separate from G2:
# the reference TX domain (TX_SIZES 5, MAX_TX_CATS 4, TXFM_PARTITION_CONTEXTS
# 21) differs from G2's reduced P2-6 domain (4/3/15), so the P3-1 rows cannot
# run in the G2 world without re-baselining expected_rdo.
if(MSVC)
  add_executable(golden_p3rd main_p3rd.c)
  target_compile_options(golden_p3rd PRIVATE /GS-)
  target_include_directories(golden_p3rd PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
endif()

# G4c/G4d: the A3 subpel-search independent oracle (main_p2search.c includes
# svt_p2search_gen.c, the verbatim mcomp.c/av1me.c extracts from
# extract_p2search.ps1). stdout = expected_p2search.txt, replayed against the
# port by src/l5_motion/tests/test_p2search_golden.cpp and (through the real
# tree) src/l6_pipeline/tests/test_md_subpel_tree.cpp.
add_executable(golden_p2search main_p2search.c)
target_include_directories(golden_p2search PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(golden_p4rps main_p4rps.c)
target_include_directories(golden_p4rps PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(golden_p4rps_f1 main_p4rps_f1.c)
target_include_directories(golden_p4rps_f1 PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(golden_p4lossless main_p4lossless.c)
target_include_directories(golden_p4lossless PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(golden_p4hbd main_p4hbd.c)
target_include_directories(golden_p4hbd PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
