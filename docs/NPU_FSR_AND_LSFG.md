# NPU FSR (Hexagon HTP v79/v81) & Bionic LSFG Integration

## 1. Changes Made

### Small Yellow Duck Frame Generation (`lsfg-vk`)
In upstream `v3.0.0-daedalus-bionic`, `lsfg-vk` was completely disabled and blocked from APK packaging (`unset GOW3_LSFG` in `run-bionic.sh` and `validate_apk.py` rejecting any `lsfg` path), which is why enabling it showed no interpolation effect.

This branch restores it for **Android Bionic (`aarch64-linux-android30`)**:
- `tools/android/bionic/build_lsfg.sh`: cross-compiles pinned `PancakeTAS/lsfg-vk` `v1.0.0` (`7113d7d`) with `tools/android/lsfg-patches/0001-turnip-kgsl-sync-fd.patch` using the NDK CMake toolchain.
- `tools/android/bionic/build_runtime.sh`: builds `out/bionic/lsfg/` when `GOW3_BIONIC_LSFG=1`.
- `tools/android/bionic/package_runtime.py`: packages `gow3port/arm64/lsfg/{liblsfg-vk.so,VkLayer_LS_frame_generation.json,LICENSE.md}`.
- `tools/android/bionic/validate_apk.py` & `tests/test_bionic_package.py`: allow the Bionic `lsfg-vk` layer while still rejecting the obsolete glibc `liblsfg-gow3.so`.
- `tools/android/bionic/run-bionic.sh`: reads `lsfg_enabled`, `lsfg_multiplier` (`2|3|4`), `lsfg_flow_scale` (`0.25|0.5|0.75|1.0`), `lsfg_hdr` (`0|1`), and `lsfg_dll` from `gow3.ini`, writes `lsfg.toml`, configures the implicit Vulkan layer via `VK_LAYER_PATH` (never `VK_INSTANCE_LAYERS`), and retries once with `DISABLE_LSFG=1` if `gow3-probe` exits with code `46` (`kLsfgFailureExitCode`).

### NPU FSR Upscaler (`fsr4_npu`) — Snapdragon 8 Elite / 8 Elite Gen 5
- `gpu/shim/gow3_fsr_npu.h` & `gpu/shim/gow3_fsr_npu.cpp`: dynamic `dlopen` backend targeting **Hexagon HTP v79 (SM8750)** and **HTP v81 (SM8850)**. Has zero compile-time dependency on proprietary Qualcomm SDK headers or `.so` files.
- `gpu/shim/gow3_settings.h` & `gpu/shim/gow3_settings.cpp`: added `UpscalerFsr4Npu` (`upscaler=fsr4_npu`).
- `gpu/shim/gow3_overlay.cpp`: added `"FSR 4 NPU (HTP)"` label.
- `scripts/launch_env.py` & `tools/android/bionic/run-bionic.sh`: stopped forcibly resetting Android `upscaler` to `off`, preserved `fsr4_npu` (and `fsr3`/`fsr4`/`fsr411`), and exported `GOW3_QNN_DIR` + `ADSP_LIBRARY_PATH`.
- `android-launcher/.../GameActivity.java`: displays `"FSR 4 NPU"` in the drawer summary.

> **Important status note**: `gow3_fsr_npu.cpp` handles SoC HTP detection, QNN runtime `dlopen`, and model presence checks, then logs status and safely returns `false` (falling back to GPU Vulkan FSR) because the actual QNN graph execution ABI depends on the specific QAIRT version and compiled INT8 FSR 4 `.wpack` model you supply.

## 2. Device Files Required at Runtime
Because proprietary binaries cannot be redistributed in the APK:
- **For `lsfg-vk`**: place your own `Lossless.dll` at `files/gow3port/Lossless.dll` (or set `lsfg_dll=` in `gow3.ini`) and set `lsfg_enabled=1`, `lsfg_multiplier=2`.
- **For NPU FSR (QNN/QAIRT)**: place the Qualcomm runtime libs for your chip under `files/gow3port/arm64/qnn/`:
  - Common: `libQnnHtp.so`, `libQnnSystem.so`
  - Snapdragon 8 Elite (v79): `libQnnHtpV79Stub.so`, `libQnnHtpV79Skel.so`
  - Snapdragon 8 Elite Gen 5 (v81): `libQnnHtpV81Stub.so`, `libQnnHtpV81Skel.so`
  - Model pack: `fsr4_lite_s8.wpack`

## 3. Building the APK via GitHub Actions
`.github/workflows/bionic-apk.yml` has been updated with `GOW3_BIONIC_LSFG: '1'` and `GOW3_BIONIC_NPU_FSR: '1'`, and now triggers on `push` to `android`, `experimental-bionic`, `main`, or manual `workflow_dispatch`.
Push your branch to your GitHub fork and run **Actions → Daedalus Fork Bionic APK → Run workflow**.
