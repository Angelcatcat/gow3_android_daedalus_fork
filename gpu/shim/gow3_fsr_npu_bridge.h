// SPDX-License-Identifier: GPL-3.0-or-later
// Bridge between gow3 TemporalUpscaler and Winlator-NeuralScale's complete
// Hexagon HTP NPU (v79/v81) FSR 4.1.1 Full + FSR 4.1.2 Lite Async pipelines.

#pragma once

#include <cstdint>
#include <string>
#include "video_core/renderer_vulkan/vk_common.h"

namespace Gow3FsrNpuBridge {

struct DispatchParams {
    vk::Instance instance{};
    vk::PhysicalDevice phys_dev{};
    vk::Device device{};
    uint32_t graphics_qf = 0;
    vk::CommandBuffer cmdbuf{};

    vk::Image color_image{};
    vk::ImageView color_view{};
    vk::Format color_format = vk::Format::eUndefined;

    vk::Image depth_image{};
    vk::ImageView depth_view{};
    vk::Format depth_format = vk::Format::eUndefined;

    vk::Image motion_image{};
    vk::ImageView motion_view{};
    vk::Format motion_format = vk::Format::eR16G16Sfloat;

    vk::Image output_image{};
    vk::ImageView output_view{};
    vk::Format output_format = vk::Format::eR16G16B16A16Sfloat;

    uint32_t render_width = 0;
    uint32_t render_height = 0;
    uint32_t output_width = 0;
    uint32_t output_height = 0;

    float jitter_x = 0.0f;
    float jitter_y = 0.0f;
    float frame_ms = 16.666f;
    float near_plane = 0.1f;
    float far_plane = 3000.0f;
    float vertical_fov = 1.0f;
    float sharpness = 0.55f;
    bool reset = false;
    bool auto_exposure = true;
};

struct DispatchResult {
    bool ok = false;
    bool used_npu = false;
    bool used_lite = false;
    uint32_t gpu_us = 0;
    uint32_t htp_us = 0;
    const char* reason = "uninitialized";
};

/// Execute one frame using FSR 4.1.1 Full (NPU Async) by default, with
/// FSR 4.1.2 Lite (NPU Async) as automatic fallback (or via GOW3_FSR4_NPU_MODE=lite).
DispatchResult Dispatch(const DispatchParams& params);

/// Release cached NPU pipelines and QNN handles.
void Shutdown();

/// Live one-line status string for the in-game HUD (exact FSR version + HTP timing or error).
std::string StatusText();

} // namespace Gow3FsrNpuBridge
