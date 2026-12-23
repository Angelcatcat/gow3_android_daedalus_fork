// SPDX-License-Identifier: GPL-3.0-or-later
// Bridge between gow3 TemporalUpscaler and Winlator-NeuralScale's complete
// Hexagon HTP NPU (v79/v81) FSR 4.1.1 Full + FSR 4.1.2 Lite Async pipelines.

#include "gow3_fsr_npu_bridge.h"

#if defined(__ANDROID__)

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>

#include "fsr4_pipeline.h"
#include "fsr411_full_gpu.h"
#include "fsr412_lite.h"

namespace Gow3FsrNpuBridge {
namespace {

std::mutex g_mutex;
bool g_vk_ready = false;
WlVkDispatch g_vk{};
std::string g_fsr4_dir;
WlFsr411FullGpu* g_full = nullptr;
WlFsr412Lite* g_lite = nullptr;
bool g_full_failed = false;
bool g_lite_failed = false;
uint64_t g_seq = 1;
uint64_t g_ok_frames = 0;
std::string g_last_err;
std::string g_last_active;
std::string g_status_text = "FSR 4 NPU (waiting)";

void LogLine(const char* msg) {
    std::printf("%s\n", msg);
    std::fflush(stdout);
}

void LogErrorOnce(const std::string& msg) {
    g_status_text = "FSR 4 NPU (" + msg + ")";
    if (g_last_err != msg) {
        g_last_err = msg;
        std::printf("FSR4-NPU ERROR: %s\n", msg.c_str());
        std::fflush(stdout);
    }
}

std::string ResolveFsr4Dir() {
    if (const char* env = std::getenv("GOW3_FSR4_NPU_DIR"); env && env[0]) {
        return env;
    }
    if (const char* env = std::getenv("GOW3_QNN_DIR"); env && env[0]) {
        return env;
    }
    return {};
}

bool PreferLiteMode() {
    const char* env = std::getenv("GOW3_FSR4_NPU_MODE");
    return env && (std::strcmp(env, "lite") == 0 || std::strcmp(env, "412") == 0);
}

void PopulateDispatch(const DispatchParams& p) {
    g_vk = WlVkDispatch{};
    g_vk.instance = static_cast<VkInstance>(p.instance);
    g_vk.phys_dev = static_cast<VkPhysicalDevice>(p.phys_dev);
    g_vk.device = static_cast<VkDevice>(p.device);
    g_vk.graphics_qf = p.graphics_qf;

    auto inst_proc = [&](const char* name) -> PFN_vkVoidFunction {
        return VULKAN_HPP_DEFAULT_DISPATCHER.vkGetInstanceProcAddr(g_vk.instance, name);
    };
    auto dev_proc = [&](const char* name) -> PFN_vkVoidFunction {
        return VULKAN_HPP_DEFAULT_DISPATCHER.vkGetDeviceProcAddr(g_vk.device, name);
    };

#define LOAD_INST(field) \
    g_vk.field = reinterpret_cast<decltype(g_vk.field)>(inst_proc("vk" #field))
#define LOAD_DEV(field) \
    g_vk.field = reinterpret_cast<decltype(g_vk.field)>(dev_proc("vk" #field))

    LOAD_INST(GetPhysicalDeviceProperties);
    LOAD_INST(GetPhysicalDeviceProperties2);
    LOAD_INST(GetPhysicalDeviceMemoryProperties);
    LOAD_INST(GetPhysicalDeviceFormatProperties);
    LOAD_INST(GetPhysicalDeviceQueueFamilyProperties);

    LOAD_DEV(GetDeviceProcAddr);
    LOAD_DEV(CreateBuffer);
    LOAD_DEV(DestroyBuffer);
    LOAD_DEV(GetBufferMemoryRequirements);
    LOAD_DEV(BindBufferMemory);
    LOAD_DEV(GetBufferDeviceAddress);
    LOAD_DEV(AllocateMemory);
    LOAD_DEV(FreeMemory);
    LOAD_DEV(MapMemory);
    LOAD_DEV(UnmapMemory);
    LOAD_DEV(CreateImage);
    LOAD_DEV(DestroyImage);
    LOAD_DEV(GetImageMemoryRequirements);
    LOAD_DEV(BindImageMemory);
    LOAD_DEV(CreateImageView);
    LOAD_DEV(DestroyImageView);
    LOAD_DEV(CreateSampler);
    LOAD_DEV(DestroySampler);
    LOAD_DEV(CreateShaderModule);
    LOAD_DEV(DestroyShaderModule);
    LOAD_DEV(CreateDescriptorSetLayout);
    LOAD_DEV(DestroyDescriptorSetLayout);
    LOAD_DEV(CreateDescriptorPool);
    LOAD_DEV(DestroyDescriptorPool);
    LOAD_DEV(AllocateDescriptorSets);
    LOAD_DEV(UpdateDescriptorSets);
    LOAD_DEV(CmdBindDescriptorSets);
    LOAD_DEV(CreatePipelineLayout);
    LOAD_DEV(DestroyPipelineLayout);
    LOAD_DEV(CreateComputePipelines);
    LOAD_DEV(DestroyPipeline);
    LOAD_DEV(CmdBindPipeline);
    LOAD_DEV(CmdPushConstants);
    LOAD_DEV(CmdDispatch);
    LOAD_DEV(CmdPipelineBarrier);
    LOAD_DEV(CmdPipelineBarrier2);
    LOAD_DEV(CmdClearColorImage);
    LOAD_DEV(CmdFillBuffer);
    LOAD_DEV(CmdCopyBuffer);
    LOAD_DEV(CmdCopyImageToBuffer);
    LOAD_DEV(CmdCopyBufferToImage);
    LOAD_DEV(CmdBlitImage);
    LOAD_DEV(CmdCopyImage);
    LOAD_DEV(DeviceWaitIdle);

    LOAD_DEV(CreateEvent);
    LOAD_DEV(DestroyEvent);
    LOAD_DEV(SetEvent);
    LOAD_DEV(ResetEvent);
    LOAD_DEV(GetEventStatus);
    LOAD_DEV(CmdSetEvent);
    LOAD_DEV(CmdResetEvent);
    LOAD_DEV(CmdWaitEvents);

    LOAD_DEV(CreateQueryPool);
    LOAD_DEV(DestroyQueryPool);
    LOAD_DEV(CmdResetQueryPool);
    LOAD_DEV(CmdWriteTimestamp);
    LOAD_DEV(GetQueryPoolResults);

    LOAD_DEV(GetDescriptorSetLayoutSizeEXT);
    LOAD_DEV(GetDescriptorSetLayoutBindingOffsetEXT);
    LOAD_DEV(GetDescriptorEXT);
    LOAD_DEV(CmdBindDescriptorBuffersEXT);
    LOAD_DEV(CmdSetDescriptorBufferOffsetsEXT);
    LOAD_DEV(CmdBindDescriptorBufferEmbeddedSamplersEXT);
    LOAD_DEV(GetAndroidHardwareBufferPropertiesANDROID);

#undef LOAD_INST
#undef LOAD_DEV

    g_vk.has_ext_ahb = (g_vk.GetAndroidHardwareBufferPropertiesANDROID != nullptr) ? 1 : 0;
    g_vk.has_sync2 = (g_vk.CmdPipelineBarrier2 != nullptr) ? 1 : 0;
    g_vk.has_qf_foreign = 1;
    g_vk.has_f16 = 1;
    g_vk.has_i8 = 1;
    g_vk.has_int_dot = 1;
    g_vk.has_8bit_storage = 1;
    g_vk.has_16bit_storage = 1;
    g_vk.has_timestamps = (g_vk.CreateQueryPool != nullptr && g_vk.CmdWriteTimestamp != nullptr) ? 1 : 0;
    if (g_vk.GetPhysicalDeviceProperties && g_vk.phys_dev) {
        VkPhysicalDeviceProperties props{};
        g_vk.GetPhysicalDeviceProperties(g_vk.phys_dev, &props);
        g_vk.timestamp_period = props.limits.timestampPeriod;
    }
    g_vk.subgroup_min = 64;
    g_vk.subgroup_max = 64;
    g_vk_ready = true;
}

WlFsr4FrameDesc MakeFrameDesc(const DispatchParams& p) {
    WlFsr4FrameDesc f{};
    f.seq = g_seq++;
    f.color.vk_image = reinterpret_cast<uint64_t>(static_cast<VkImage>(p.color_image));
    f.color.vk_view = reinterpret_cast<uint64_t>(static_cast<VkImageView>(p.color_view));
    f.color.vk_format = static_cast<uint32_t>(p.color_format);
    f.color.vk_layout = VK_IMAGE_LAYOUT_GENERAL;
    f.color.width = p.render_width;
    f.color.height = p.render_height;
    f.color.aspect = VK_IMAGE_ASPECT_COLOR_BIT;

    f.depth.vk_image = reinterpret_cast<uint64_t>(static_cast<VkImage>(p.depth_image));
    f.depth.vk_view = reinterpret_cast<uint64_t>(static_cast<VkImageView>(p.depth_view));
    f.depth.vk_format = static_cast<uint32_t>(p.depth_format);
    f.depth.vk_layout = VK_IMAGE_LAYOUT_GENERAL;
    f.depth.width = p.render_width;
    f.depth.height = p.render_height;
    f.depth.aspect = VK_IMAGE_ASPECT_DEPTH_BIT;

    f.motion.vk_image = reinterpret_cast<uint64_t>(static_cast<VkImage>(p.motion_image));
    f.motion.vk_view = reinterpret_cast<uint64_t>(static_cast<VkImageView>(p.motion_view));
    f.motion.vk_format = static_cast<uint32_t>(p.motion_format);
    f.motion.vk_layout = VK_IMAGE_LAYOUT_GENERAL;
    f.motion.width = p.render_width;
    f.motion.height = p.render_height;
    f.motion.aspect = VK_IMAGE_ASPECT_COLOR_BIT;

    f.output.vk_image = reinterpret_cast<uint64_t>(static_cast<VkImage>(p.output_image));
    f.output.vk_view = reinterpret_cast<uint64_t>(static_cast<VkImageView>(p.output_view));
    f.output.vk_format = static_cast<uint32_t>(p.output_format);
    f.output.vk_layout = VK_IMAGE_LAYOUT_GENERAL;
    f.output.width = p.output_width;
    f.output.height = p.output_height;
    f.output.aspect = VK_IMAGE_ASPECT_COLOR_BIT;

    f.render_w = p.render_width;
    f.render_h = p.render_height;
    f.output_w = p.output_width;
    f.output_h = p.output_height;
    f.jitter_x = p.jitter_x;
    f.jitter_y = p.jitter_y;
    f.mv_scale_x = 1.0f;
    f.mv_scale_y = 1.0f;
    f.pre_exposure = 1.0f;
    f.sharpness = p.sharpness;
    f.frame_time_ms = p.frame_ms;
    f.camera_near = p.near_plane;
    f.camera_far = p.far_plane;
    f.camera_fov_y = p.vertical_fov;
    if (p.reset) f.flags |= WLFSR4_FLAG_RESET;
    if (p.auto_exposure) f.flags |= WLFSR4_FLAG_AUTO_EXPOSURE;
    f.api_source = WLFSR4_API_FFX_VK;
    return f;
}

void ResetLocked() {
    if (g_full) {
        wl_fsr411_full_gpu_destroy(g_full);
        g_full = nullptr;
    }
    if (g_lite) {
        wl_fsr412_lite_destroy(g_lite);
        g_lite = nullptr;
    }
    g_full_failed = false;
    g_lite_failed = false;
    g_vk_ready = false;
    g_ok_frames = 0;
    g_last_err.clear();
    g_last_active.clear();
}

void LogActive(const char* version, const DispatchParams& p, const DispatchResult& res) {
    ++g_ok_frames;
    char hud[160];
    if (res.used_npu && res.htp_us > 0) {
        std::snprintf(hud, sizeof(hud), "%s (HTP %.1fms)", version, res.htp_us / 1000.0f);
    } else if (res.used_npu) {
        std::snprintf(hud, sizeof(hud), "%s (HTP)", version);
    } else {
        std::snprintf(hud, sizeof(hud), "%s (GPU)", version);
    }
    g_status_text = hud;
    const std::string ver(version);
    if (g_last_active != ver || (g_ok_frames % 300 == 0)) {
        g_last_active = ver;
        std::printf("FSR4-NPU ACTIVE: version=%s used_npu=%d %ux%u->%ux%u gpu_us=%u htp_us=%u frame=%llu reason=%s\n",
                    version,
                    res.used_npu ? 1 : 0,
                    p.render_width, p.render_height,
                    p.output_width, p.output_height,
                    res.gpu_us, res.htp_us,
                    static_cast<unsigned long long>(g_ok_frames),
                    res.reason ? res.reason : "ok");
        std::fflush(stdout);
    }
}

} // namespace

DispatchResult Dispatch(const DispatchParams& params) {
    std::lock_guard<std::mutex> lock(g_mutex);
    DispatchResult res{};
    if (!params.device || !params.cmdbuf || !params.color_image || !params.depth_image ||
        !params.motion_image || !params.output_image) {
        res.reason = "npu-invalid-params";
        LogErrorOnce("npu-invalid-params");
        return res;
    }
    if (!g_vk_ready || g_vk.device != static_cast<VkDevice>(params.device)) {
        ResetLocked();
        g_fsr4_dir = ResolveFsr4Dir();
        if (g_fsr4_dir.empty()) {
            res.reason = "missing-GOW3_QNN_DIR";
            LogErrorOnce("missing-GOW3_QNN_DIR (set GOW3_FSR4_NPU_DIR or GOW3_QNN_DIR)");
            return res;
        }
        std::printf("FSR4-NPU INIT: dir=%s preferred_mode=%s %ux%u->%ux%u\n",
                    g_fsr4_dir.c_str(),
                    PreferLiteMode() ? "lite(4.1.2)" : "full(4.1.1)",
                    params.render_width, params.render_height,
                    params.output_width, params.output_height);
        std::fflush(stdout);
        PopulateDispatch(params);
    }

    const WlFsr4FrameDesc frame = MakeFrameDesc(params);
    const VkCommandBuffer cb = static_cast<VkCommandBuffer>(params.cmdbuf);
    const VkImage color_img = static_cast<VkImage>(params.color_image);
    const VkFormat color_fmt = static_cast<VkFormat>(params.color_format);
    const VkImage depth_img = static_cast<VkImage>(params.depth_image);
    const VkFormat depth_fmt = static_cast<VkFormat>(params.depth_format);
    const VkImage motion_img = static_cast<VkImage>(params.motion_image);
    const VkFormat motion_fmt = static_cast<VkFormat>(params.motion_format);
    const VkImage out_img = static_cast<VkImage>(params.output_image);
    const VkFormat out_fmt = static_cast<VkFormat>(params.output_format);
    const VkImageUsageFlags out_usage =
        VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
        VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;

    auto try_full = [&]() -> bool {
        if (g_full_failed) return false;
        if (!g_full) {
            LogLine("FSR4-NPU: creating FSR 4.1.1 Full (NPU Async)...");
            g_full = wl_fsr411_full_gpu_create(&g_vk, g_fsr4_dir.c_str(), "async_eco");
            if (!g_full) {
                g_full_failed = true;
                res.reason = "fsr411-full-create-failed";
                LogErrorOnce("fsr411-full-create-failed (check libQnnHtp.so, libQnnHtpPrepare.so, adsp/, fsr411_full/)");
                return false;
            }
            LogLine("FSR4-NPU: FSR 4.1.1 Full (NPU Async) created OK");
        }
        int used_npu = 0;
        uint32_t gpu_us = 0, htp_us = 0;
        uint64_t dispatches = 0;
        const char* reason = nullptr;
        const int rc = wl_fsr411_full_gpu_dispatch(
            g_full, cb, &frame,
            color_img, color_fmt, depth_img, depth_fmt, motion_img, motion_fmt,
            VK_NULL_HANDLE, VK_FORMAT_UNDEFINED, out_img, out_fmt, out_usage,
            params.output_width, params.output_height,
            /*use_npu=*/1, /*npu_sync=*/0, params.sharpness,
            &used_npu, &gpu_us, &htp_us, &dispatches, &reason);
        if (rc >= 1) {
            res.ok = true;
            res.used_npu = (used_npu != 0);
            res.used_lite = false;
            res.gpu_us = gpu_us;
            res.htp_us = htp_us;
            res.reason = reason ? reason : "fsr411-full-npu-async";
            LogActive("FSR 4.1.1 Full (NPU Async)", params, res);
            return true;
        }
        if (reason) {
            res.reason = reason;
            LogErrorOnce(std::string("fsr411-full-dispatch-failed: ") + reason);
        }
        return false;
    };

    auto try_lite = [&]() -> bool {
        if (g_lite_failed) return false;
        if (!g_lite) {
            LogLine("FSR4-NPU: creating FSR 4.1.2 Lite (NPU Async)...");
            g_lite = wl_fsr412_lite_create(&g_vk, g_fsr4_dir.c_str(), "async_eco");
            if (!g_lite) {
                g_lite_failed = true;
                res.reason = "fsr412-lite-create-failed";
                LogErrorOnce("fsr412-lite-create-failed (check libQnnHtp.so, adsp/, fsr412_lite/)");
                return false;
            }
            LogLine("FSR4-NPU: FSR 4.1.2 Lite (NPU Async) created OK");
        }
        int used_npu = 0;
        uint32_t gpu_us = 0, htp_us = 0;
        uint64_t dispatches = 0;
        const char* reason = nullptr;
        const int rc = wl_fsr412_lite_dispatch(
            g_lite, cb, &frame,
            color_img, color_fmt, params.render_width, params.render_height,
            depth_img, depth_fmt, motion_img, motion_fmt,
            VK_NULL_HANDLE, VK_FORMAT_UNDEFINED, out_img, out_fmt, out_usage,
            params.output_width, params.output_height,
            /*use_npu=*/1, /*npu_sync=*/0, params.sharpness,
            &used_npu, &gpu_us, &htp_us, &dispatches, &reason);
        if (rc >= 1) {
            res.ok = true;
            res.used_npu = (used_npu != 0);
            res.used_lite = true;
            res.gpu_us = gpu_us;
            res.htp_us = htp_us;
            res.reason = reason ? reason : "fsr412-lite-npu-async";
            LogActive("FSR 4.1.2 Lite (NPU Async)", params, res);
            return true;
        }
        if (reason) {
            res.reason = reason;
            LogErrorOnce(std::string("fsr412-lite-dispatch-failed: ") + reason);
        }
        return false;
    };

    if (PreferLiteMode()) {
        if (try_lite()) return res;
        if (try_full()) return res;
    } else {
        if (try_full()) return res;
        if (try_lite()) return res;
    }
    return res;
}

void Shutdown() {
    std::lock_guard<std::mutex> lock(g_mutex);
    ResetLocked();
}

std::string StatusText() {
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_status_text;
}

} // namespace Gow3FsrNpuBridge

#else

namespace Gow3FsrNpuBridge {

DispatchResult Dispatch(const DispatchParams&) {
    DispatchResult res{};
    res.reason = "npu-fsr-android-only";
    return res;
}

void Shutdown() {}

std::string StatusText() {
    return "FSR 4 NPU (android only)";
}

} // namespace Gow3FsrNpuBridge

#endif
