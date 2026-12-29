# GitHub Actions CI audit - CPU-only Windows workflow

Date: 2026-12-27

Status: **actual GitHub Actions run succeeded** for the CPU-only Windows
workflow.

## Workflow and commit

- Workflow: `.github/workflows/windows-ci.yml`
- CI-only commit: `c99b330a1e04cdeb30b5fd6a053a2e8e0407d5d5`
  - message: `CI: add CPU-only Windows workflow and no-driver gpurt path`
- Branch pushed: `ci-audit-20261227` (origin `Dabaski/CuSV1`, public repo)
- Pushed commit contains only the workflow, `CMakeLists.txt`,
  `src/l2_gpurt/CMakeLists.txt`, `src/l2_gpurt/gpurt.cpp`,
  `src/l2_gpurt/tests/test_no_driver.cpp`, and
  `tools/ci/run_without_nvcuda.ps1`. Unrelated dirty working-tree files were
  not committed.

## Actual GitHub Actions run

- Run ID: `52136694814`
- URL: <https://github.com/Dabaski/CuSV1/actions/runs/52136694814>
- Event: `push`
- Head branch: `ci-audit-20261227`
- Head SHA: `c99b330a1e04cdeb30b5fd6a053a2e8e0407d5d5`
- Created: `2026-12-27T16:20:15Z`
- Completed: `2026-12-27T16:37:18Z`
- Conclusion: **`success`**
- Raw log retained at `build/n2_ref_probe/gh_actions_run_52136694814.log`
  (104,373 bytes)
- Run metadata retained at
  `build/n2_ref_probe/gh_actions_run_52136694814.json`

Job: `windows-release` (database ID `161215853858`)
- All steps concluded `success`:
  - Set up job
  - Check out repository
  - Install CUDA 12.2 Toolkit
  - Configure CMake
  - Build Release
  - Run CTest
  - Verify primitive GATE
  - Post Check out repository
- Actual log CTest result:
  ```text
  100% tests passed, 0 tests failed out of 24
  Total Test time (real) =  32.60 sec
  ```
- Actual log test 4:
  ```text
  4/24 Test  #4: l2_gpurt_nodriver ................   Passed    2.07 sec
  ```

## Requested audit checklist

### 1. CUDA toolkit version versus project minimum and AGENTS.md
- The workflow installs CUDA `12.2.2` with
  `Jimver/cuda-toolkit@v0.2.36`.
- The project is explicitly the **SVT-AV1 CUDA 12.2 port** in `AGENTS.md`
  section 9 ("SVT-AV1 CUDA 12.2 port"), `docs/project_status.md` ("CUDA 12.2"),
  and `docs/ffmpeg_integration.md`.
- The build uses `find_package(CUDAToolkit QUIET)` without a stricter numeric
  minimum in CMake; CUDA 12.2.2 satisfies the CUDA 12.2 target.
- Actual GitHub run environment confirmed `CUDA_PATH` =
  `C:\Program Files\NVIDIA GPU Computing Toolkit\CUDA\v12.2` in the GATE step.

### 2. All 23 existing CTest cases on a machine without an NVIDIA driver
- With the new no-driver test, the current suite is **24 tests**.
- Locally simulated no-driver run: invalid `nvcuda.dll` was placed next to
  every test executable, `av1_gpu_cli.exe`, and the new probe for the duration
  of the run (removed in `finally`).
- Result: **24/24 passed, 0 failed**, total time **31.56 s**.
- The actual GitHub run on a hosted runner without an NVIDIA driver also passed
  **24/24**.

### 3. GPU-dependent tests skip explicitly rather than silently passing
- Local verbose no-driver CTest log:
  `build/n2_ref_probe/ctest_nodriver_verbose.log`
- Counted **86** explicit `MESSAGE: SKIP: no CUDA device` lines, across:
  - Test 3 `l2_gpurt`: 4 skips
  - Test 5 `l3_transforms`: 11 skips
  - Test 6 `l4_intra`: 51 skips
  - Test 7 `l5_motion`: 2 skips
  - Test 10 `pipeline`: 17 skips
  - Test 22 `cli`: 1 skip
- The GitHub log uses `--output-on-failure`, so skip lines are not printed for
  passing tests there; the local verbose run with the same binaries and the
  shadowed driver proves the skip paths.

### 4. Test proving deviceCount() returns 0 without nvcuda.dll
- Added `src/l2_gpurt/tests/test_no_driver.cpp`.
- Added launcher `tools/ci/run_without_nvcuda.ps1`, which copies the probe into
  a temporary directory containing an invalid `nvcuda.dll` and runs it there.
- Output measured locally:
  ```text
  deviceCount=0
  context_error=CUDA driver nvcuda.dll is not available
  gpucontext_error=CUDA driver nvcuda.dll is not available
  PASS: deviceCount()=0 and context creation reports the documented error without nvcuda.dll
  ```
- Registered as CTest `l2_gpurt_nodriver`; passed locally and on GitHub Actions.

### 5. Test proving context creation fails with the documented error
- The same probe calls `gpurt::context()` and the default `gpurt::GpuContext`.
- Both fail with exactly:
  `CUDA driver nvcuda.dll is not available`
- The message is produced by the new guard in
  `src/l2_gpurt/gpurt.cpp`, before any delay-loaded CUDA entry point is called.

### 6. Delay-loaded executable starts successfully without the NVIDIA driver
- `src/l2_gpurt/CMakeLists.txt` applies `/DELAYLOAD:nvcuda.dll` and
  `delayimp` to `av1_gpurt` publicly on MSVC.
- `dumpbin /dependents` on `av1_l2_gpurt_tests.exe` lists `nvcuda.dll` under
  **delay load dependencies**, not as a normal load-time import.
- With invalid `nvcuda.dll` shadowing the test executables, all 24 tests
  started and passed; the dedicated probe observed `deviceCount=0`.
- Actual GitHub Actions run on a runner without an NVIDIA driver passed 24/24.

### 7. Run the workflow on GitHub Actions and retain the actual result
- Done: run `52136694814`, conclusion `success`, URL
  <https://github.com/Dabaski/CuSV1/actions/runs/52136694814>.
- Raw log and JSON metadata are retained under `build/n2_ref_probe/`.

### 8. Do not weaken existing GPU-machine tests
- No existing test assertions were removed or relaxed.
- After the delay-load change, the local GPU machine ran the full 24-test suite:
  **24/24 passed, 0 failed**, total time **410.55 s**.
- The `l2_gpurt` GPU tests still execute on the RTX 3090: 7/7 cases,
  19/19 assertions passed; the GPU-dependent tests only skip when
  `deviceCount()` is 0.

## Code changed for the audit

- `.github/workflows/windows-ci.yml` - CPU-only hosted CI on `windows-2022`,
  CUDA 12.2.2, build, CTest, GATE SHA-256 check.
- `src/l2_gpurt/gpurt.cpp` - `LoadLibraryW(L"nvcuda.dll")` probe,
  `deviceCount()` returns 0 when unavailable, `context()` throws the documented
  error.
- `src/l2_gpurt/CMakeLists.txt` - MSVC delay-load linkage and new probe target
  + CTest `l2_gpurt_nodriver`.
- `src/l2_gpurt/tests/test_no_driver.cpp` - explicit no-driver assertions.
- `tools/ci/run_without_nvcuda.ps1` - shadow-directory launcher for the probe.
