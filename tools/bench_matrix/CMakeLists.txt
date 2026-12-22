# tools/bench_matrix - the configuration-matrix benchmark tool (own target,
# NOT a ctest; same class as tools/bench). Measures CuSV1 encode speed over
# the Av1GpuEnc C ABI and reference decode speed (ffmpeg/libdav1d) across
# resolution / fps / quality / GOP / tile / filter / chroma / bit-depth /
# source-pattern configurations, and ranks the results to point at where
# optimization is needed. Measurement only; run the exe manually. See
# docs/development.md "Benchmarks".
add_executable(av1_bench_matrix bench_matrix.cpp bench_matrix_core.cpp)
target_include_directories(av1_bench_matrix PRIVATE
  ${PROJECT_SOURCE_DIR}/src/l2_gpurt)
target_link_libraries(av1_bench_matrix PRIVATE
  av1_api av1_gpurt)
