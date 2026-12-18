# l20_api - the C ABI session boundary above the layer stack (P4-8).
# P4-8 wires the single-frame keyframe path over the existing l6 keyframe walk
# (pipeline::encodeFrameChromaQ / encodeFrameAuto64x64Q) and the generic P4-1
# bitstream writer; the FFmpeg-facing contract is
# include/cusv1/av1_gpu_enc.h (docs/ffmpeg_integration.md).
add_library(av1_api STATIC av1_gpu_enc.cpp)
target_include_directories(av1_api PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(av1_api PUBLIC av1_pipeline av1_bitstream PRIVATE av1_encoder)
