// SPDX-License-Identifier: GPL-2.0-or-later
// gow3: Qualcomm Hexagon HTP (v79 / v81) NPU FSR upscaler backend interface.
// Dynamically loads QNN/QAIRT runtime libraries at run time (no proprietary SDK
// headers or binaries are linked or redistributed).

#pragma once

#include <cstdint>

namespace Gow3FsrNpu {

enum class HtpArch : int {
    Unknown = 0,
    V79 = 79, // Snapdragon 8 Elite (SM8750)
    V81 = 81, // Snapdragon 8 Elite Gen 5 (SM8850)
};

struct Status {
    bool available = false;
    bool initialized = false;
    HtpArch htp_arch = HtpArch::Unknown;
    const char* reason = "uninitialized";
};

/// Detect Hexagon HTP generation from Android SoC properties / sysfs.
HtpArch DetectHtpArch();

/// Probe QNN/QAIRT runtime libraries (libQnnHtp.so + V79/V81 Stub + Skel path)
/// and optional FSR 4 INT8 model pack without allocating heavy NPU graphs.
Status Probe();

/// Initialize the QNN HTP session and prepare buffers for the target extents.
/// Returns false with a descriptive Status::reason when unavailable so callers
/// can fall back cleanly to GPU Vulkan FSR 3.1 / FSR 4.1.1.
bool Init(uint32_t render_width, uint32_t render_height,
          uint32_t output_width, uint32_t output_height,
          const char* model_path = nullptr);

/// Submit one frame (zero-copy AHardwareBuffer fd handles when available) to
/// the Hexagon HTP NPU graph. Returns false if the session is inactive or the
/// HTP graph execution failed.
bool DispatchFrame(int color_ahb_fd, int depth_ahb_fd, int motion_ahb_fd,
                   int output_ahb_fd, float jitter_x, float jitter_y,
                   float frame_ms);

/// Release QNN context, graphs, and dlopen handles.
void Shutdown();

/// Last known status snapshot.
Status GetStatus();

} // namespace Gow3FsrNpu
