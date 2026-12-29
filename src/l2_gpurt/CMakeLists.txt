find_package(CUDAToolkit QUIET)

add_library(av1_gpurt STATIC gpurt.cpp)
target_include_directories(av1_gpurt PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(av1_gpurt PUBLIC av1_core)
if(CUDAToolkit_FOUND)
  target_link_libraries(av1_gpurt PUBLIC CUDA::nvrtc CUDA::cudart CUDA::cuda_driver)
  if(MSVC)
    # Keep the runtime loadable on CPU-only CI runners where nvcuda.dll
    # (the NVIDIA driver) is absent; gpurt::deviceCount() probes it first.
    target_link_options(av1_gpurt PUBLIC "/DELAYLOAD:nvcuda.dll")
    target_link_libraries(av1_gpurt PUBLIC delayimp)
  endif()
endif()

add_executable(av1_l2_gpurt_tests tests/test_harness.cpp tests/test_gpurt.cpp)
target_include_directories(av1_l2_gpurt_tests PRIVATE ${PROJECT_SOURCE_DIR}/third_party/doctest)
target_link_libraries(av1_l2_gpurt_tests PRIVATE av1_gpurt)
av1_cuda_test(l2_gpurt av1_l2_gpurt_tests)

# CPU-only CI audit: run a small gpurt probe in a shadow directory with an
# invalid nvcuda.dll so LoadLibraryW fails without changing the real system.
if(WIN32)
  find_program(AV1_CI_POWERSHELL NAMES powershell pwsh)
  add_executable(av1_l2_gpurt_nodriver_test tests/test_no_driver.cpp)
  target_link_libraries(av1_l2_gpurt_nodriver_test PRIVATE av1_gpurt)
  if(AV1_CI_POWERSHELL)
    add_test(NAME l2_gpurt_nodriver
      COMMAND ${AV1_CI_POWERSHELL} -NoProfile -ExecutionPolicy Bypass
              -File ${PROJECT_SOURCE_DIR}/tools/ci/run_without_nvcuda.ps1
              -ExePath $<TARGET_FILE:av1_l2_gpurt_nodriver_test>)
    if(CUDAToolkit_FOUND AND DEFINED CUDAToolkit_BIN_DIR)
      set_tests_properties(l2_gpurt_nodriver PROPERTIES ENVIRONMENT_MODIFICATION
        "PATH=path_list_prepend:${CUDAToolkit_BIN_DIR}")
    endif()
  endif()
endif()
