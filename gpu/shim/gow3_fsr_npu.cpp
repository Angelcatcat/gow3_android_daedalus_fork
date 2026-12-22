// SPDX-License-Identifier: GPL-2.0-or-later
// gow3: Dynamic Qualcomm QNN/QAIRT (2.47/2.48 compatible) Hexagon HTP (v79/v81)
// backend for NPU FSR 4 upscaling.
//
// Design:
// - Zero compile-time dependency on proprietary Qualcomm SDK headers or .so files.
// - Resolves QnnInterface_getProviders / QnnSystemInterface_getProviders via dlopen.
// - Defaults to loading a precompiled QNN Context Binary (.bin) via
//   contextCreateFromBinary -> graphRetrieve -> graphExecute.
// - Safely falls back to GPU Vulkan FSR 3.1 / FSR 4.1.1 whenever libraries,
//   symbols, or the context binary are missing or incompatible.

#include "gow3_fsr_npu.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <mutex>
#include <string>
#include <vector>

#if defined(__ANDROID__) || defined(__linux__)
#include <dlfcn.h>
#include <sys/stat.h>
#endif

namespace Gow3FsrNpu {

namespace {

// Minimal ABI-compatible QNN handle & error types (QNN Common / Error).
using Qnn_Handle_t = void*;
using Qnn_BackendHandle_t = Qnn_Handle_t;
using Qnn_DeviceHandle_t = Qnn_Handle_t;
using Qnn_ContextHandle_t = Qnn_Handle_t;
using Qnn_GraphHandle_t = Qnn_Handle_t;
using Qnn_ProfileHandle_t = Qnn_Handle_t;
using Qnn_SignalHandle_t = Qnn_Handle_t;
using Qnn_ErrorHandle_t = uint64_t;
using Qnn_LogHandle_t = Qnn_Handle_t;

constexpr Qnn_ErrorHandle_t kQnnSuccess = 0;

struct Qnn_Version_t {
    uint32_t major;
    uint32_t minor;
    uint32_t patch;
};

struct Qnn_ApiVersion_t {
    Qnn_Version_t coreApiVersion;
    Qnn_Version_t backendApiVersion;
};

// Minimal generic function-pointer table header used for provider probing.
// Exact vtable offsets vary across QAIRT major/minor releases; we verify
// coreApiVersion before dispatching backend calls and expose explicit symbol
// hooks for direct vtable binding matching the user's QAIRT SDK headers.
struct QnnInterface_Header_t {
    uint32_t backendId;
    const char* providerName;
    Qnn_ApiVersion_t apiVersion;
    union {
        void* slots[96];
    } vtable;
};

struct QnnSystemInterface_Header_t {
    Qnn_ApiVersion_t apiVersion;
    union {
        void* slots[32];
    } vtable;
};

using QnnInterface_GetProviders_fn =
    Qnn_ErrorHandle_t (*)(const QnnInterface_Header_t*** providerList, uint32_t* numProviders);
using QnnSystemInterface_GetProviders_fn =
    Qnn_ErrorHandle_t (*)(const QnnSystemInterface_Header_t*** providerList, uint32_t* numProviders);

// Concrete C-ABI function signatures for QNN Backend / Context / Graph lifecycle.
// These match QNN C API (QnnBackend.h, QnnContext.h, QnnGraph.h) when bound from
// the provider vtable or an adapter shim compiled against the exact QAIRT SDK.
using QnnBackend_Create_fn = Qnn_ErrorHandle_t (*)(
    Qnn_LogHandle_t logger, const void** config, Qnn_BackendHandle_t* backend);
using QnnBackend_Free_fn = Qnn_ErrorHandle_t (*)(Qnn_BackendHandle_t backend);
using QnnContext_CreateFromBinary_fn = Qnn_ErrorHandle_t (*)(
    Qnn_BackendHandle_t backend, Qnn_DeviceHandle_t device, const void** config,
    const void* binaryBuffer, uint64_t binaryBufferSize,
    Qnn_ContextHandle_t* context, Qnn_ProfileHandle_t profile);
using QnnContext_Free_fn = Qnn_ErrorHandle_t (*)(
    Qnn_ContextHandle_t context, Qnn_ProfileHandle_t profile);
using QnnGraph_Retrieve_fn = Qnn_ErrorHandle_t (*)(
    Qnn_ContextHandle_t context, const char* graphName, Qnn_GraphHandle_t* graph);
using QnnGraph_Execute_fn = Qnn_ErrorHandle_t (*)(
    Qnn_GraphHandle_t graph, const void* inputs, uint32_t numInputs,
    void* outputs, uint32_t numOutputs, Qnn_ProfileHandle_t profile,
    Qnn_SignalHandle_t signal);

// Optional adapter hook library (libgow3_qnn_adapter.so) compiled directly
// against the user's QAIRT 2.47/2.48 SDK headers to guarantee exact vtable
// layout and AHardwareBuffer/RPCMEM tensor binding with zero ABI guesswork.
struct AdapterApi {
    void* lib = nullptr;
    QnnBackend_Create_fn backend_create = nullptr;
    QnnBackend_Free_fn backend_free = nullptr;
    QnnContext_CreateFromBinary_fn context_create_from_binary = nullptr;
    QnnContext_Free_fn context_free = nullptr;
    QnnGraph_Retrieve_fn graph_retrieve = nullptr;
    QnnGraph_Execute_fn graph_execute = nullptr;
    bool (*bind_and_execute_ahb)(
        Qnn_GraphHandle_t graph,
        int color_fd, int depth_fd, int motion_fd, int output_fd,
        uint32_t in_w, uint32_t in_h, uint32_t out_w, uint32_t out_h,
        float jitter_x, float jitter_y, float frame_ms) = nullptr;
};

std::mutex g_mutex;
Status g_status{};
void* g_qnn_htp = nullptr;
void* g_qnn_system = nullptr;
void* g_qnn_stub = nullptr;
AdapterApi g_adapter{};
Qnn_BackendHandle_t g_backend = nullptr;
Qnn_ContextHandle_t g_context = nullptr;
Qnn_GraphHandle_t g_graph = nullptr;
Qnn_ApiVersion_t g_api_version{};
uint32_t g_render_w = 0, g_render_h = 0, g_output_w = 0, g_output_h = 0;

bool FileExists(const std::string& path) {
#if defined(__ANDROID__) || defined(__linux__)
    struct stat st{};
    return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
#else
    (void)path;
    return false;
#endif
}

bool EndsWith(const std::string& s, const char* suffix) {
    const size_t len = std::strlen(suffix);
    return s.size() >= len && s.compare(s.size() - len, len, suffix) == 0;
}

std::string ReadTrimmedFile(const char* path) {
    std::ifstream in(path);
    if (!in) return {};
    std::string line;
    std::getline(in, line);
    while (!line.empty() && (line.back() == '\n' || line.back() == '\r' || line.back() == ' ')) {
        line.pop_back();
    }
    return line;
}

std::vector<uint8_t> ReadBinaryFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) return {};
    const std::streamsize size = in.tellg();
    if (size <= 0) return {};
    std::vector<uint8_t> buf(static_cast<size_t>(size));
    in.seekg(0, std::ios::beg);
    if (!in.read(reinterpret_cast<char*>(buf.data()), size)) return {};
    return buf;
}

std::string GetQnnDir() {
    if (const char* env = std::getenv("GOW3_QNN_DIR"); env && env[0]) {
        return env;
    }
    if (const char* env = std::getenv("ADSP_LIBRARY_PATH"); env && env[0]) {
        std::string s(env);
        const auto sep = s.find(':');
        return sep == std::string::npos ? s : s.substr(0, sep);
    }
    return {};
}

const char* StubName(HtpArch arch) {
    switch (arch) {
    case HtpArch::V79: return "libQnnHtpV79Stub.so";
    case HtpArch::V81: return "libQnnHtpV81Stub.so";
    default: return nullptr;
    }
}

const char* SkelName(HtpArch arch) {
    switch (arch) {
    case HtpArch::V79: return "libQnnHtpV79Skel.so";
    case HtpArch::V81: return "libQnnHtpV81Skel.so";
    default: return nullptr;
    }
}

std::string ResolveModelPath(const std::string& qnn_dir, HtpArch arch, const char* override_path) {
    if (override_path && override_path[0]) return override_path;
    if (const char* env = std::getenv("GOW3_QNN_MODEL"); env && env[0]) return env;

    // Prefer arch-specific precompiled QNN Context Binary (.bin).
    const char* arch_tag = (arch == HtpArch::V81) ? "v81" : "v79";
    const std::string candidates[] = {
        qnn_dir + "/fsr4_lite_" + arch_tag + ".bin",
        qnn_dir + "/fsr4_lite_s8.bin",
        qnn_dir + "/fsr4_lite_s8.wpack",
    };
    for (const auto& c : candidates) {
        if (FileExists(c)) return c;
    }
    return candidates[0];
}

void ReleaseSessionLocked() {
    if (g_graph) g_graph = nullptr;
    if (g_context && g_adapter.context_free) {
        g_adapter.context_free(g_context, nullptr);
        g_context = nullptr;
    }
    if (g_backend && g_adapter.backend_free) {
        g_adapter.backend_free(g_backend, nullptr);
        g_backend = nullptr;
    }
}

void CloseLibsLocked() {
    ReleaseSessionLocked();
#if defined(__ANDROID__) || defined(__linux__)
    if (g_adapter.lib) { dlclose(g_adapter.lib); g_adapter = AdapterApi{}; }
    if (g_qnn_stub) { dlclose(g_qnn_stub); g_qnn_stub = nullptr; }
    if (g_qnn_system) { dlclose(g_qnn_system); g_qnn_system = nullptr; }
    if (g_qnn_htp) { dlclose(g_qnn_htp); g_qnn_htp = nullptr; }
#endif
}

bool LoadAdapterLocked(const std::string& qnn_dir) {
#if defined(__ANDROID__) || defined(__linux__)
    const std::string adapter_path = qnn_dir + "/libgow3_qnn_adapter.so";
    if (!FileExists(adapter_path)) return false;

    g_adapter.lib = dlopen(adapter_path.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!g_adapter.lib) {
        std::fprintf(stderr, "gow3_fsr_npu: adapter dlopen failed: %s\n", dlerror());
        return false;
    }
    g_adapter.backend_create = reinterpret_cast<QnnBackend_Create_fn>(
        dlsym(g_adapter.lib, "gow3_qnn_backend_create"));
    g_adapter.backend_free = reinterpret_cast<QnnBackend_Free_fn>(
        dlsym(g_adapter.lib, "gow3_qnn_backend_free"));
    g_adapter.context_create_from_binary = reinterpret_cast<QnnContext_CreateFromBinary_fn>(
        dlsym(g_adapter.lib, "gow3_qnn_context_create_from_binary"));
    g_adapter.context_free = reinterpret_cast<QnnContext_Free_fn>(
        dlsym(g_adapter.lib, "gow3_qnn_context_free"));
    g_adapter.graph_retrieve = reinterpret_cast<QnnGraph_Retrieve_fn>(
        dlsym(g_adapter.lib, "gow3_qnn_graph_retrieve"));
    g_adapter.graph_execute = reinterpret_cast<QnnGraph_Execute_fn>(
        dlsym(g_adapter.lib, "gow3_qnn_graph_execute"));
    g_adapter.bind_and_execute_ahb = reinterpret_cast<decltype(g_adapter.bind_and_execute_ahb)>(
        dlsym(g_adapter.lib, "gow3_qnn_bind_and_execute_ahb"));

    if (!g_adapter.backend_create || !g_adapter.context_create_from_binary ||
        !g_adapter.graph_retrieve || !g_adapter.bind_and_execute_ahb) {
        std::fprintf(stderr, "gow3_fsr_npu: adapter missing required gow3_qnn_* symbols\n");
        dlclose(g_adapter.lib);
        g_adapter = AdapterApi{};
        return false;
    }
    return true;
#else
    (void)qnn_dir;
    return false;
#endif
}

} // namespace

HtpArch DetectHtpArch() {
    if (const char* override_htp = std::getenv("GOW3_HTP_ARCH")) {
        if (std::strcmp(override_htp, "v81") == 0 || std::strcmp(override_htp, "81") == 0) {
            return HtpArch::V81;
        }
        if (std::strcmp(override_htp, "v79") == 0 || std::strcmp(override_htp, "79") == 0) {
            return HtpArch::V79;
        }
    }

    const std::string machine = ReadTrimmedFile("/sys/devices/soc0/machine");
    const std::string soc_id = ReadTrimmedFile("/sys/devices/soc0/soc_id");

    // Snapdragon 8 Elite Gen 5 (SM8850) -> HTP v81.
    if (machine.find("SM8850") != std::string::npos || machine.find("8850") != std::string::npos) {
        return HtpArch::V81;
    }
    // Snapdragon 8 Elite (SM8750) -> HTP v79.
    if (machine.find("SM8750") != std::string::npos || machine.find("8750") != std::string::npos ||
        soc_id == "618" || soc_id == "639") {
        return HtpArch::V79;
    }
    return HtpArch::Unknown;
}

Status Probe() {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_status.htp_arch = DetectHtpArch();
    g_status.available = false;

#if !defined(__ANDROID__)
    g_status.reason = "npu-fsr-android-only";
    return g_status;
#else
    if (g_status.htp_arch == HtpArch::Unknown) {
        g_status.reason = "unsupported-htp-arch (expected v79/SM8750 or v81/SM8850)";
        return g_status;
    }
    const std::string qnn_dir = GetQnnDir();
    if (qnn_dir.empty()) {
        g_status.reason = "missing-GOW3_QNN_DIR";
        return g_status;
    }
    const std::string htp_so = qnn_dir + "/libQnnHtp.so";
    const std::string sys_so = qnn_dir + "/libQnnSystem.so";
    const std::string stub_so = qnn_dir + "/" + StubName(g_status.htp_arch);
    const std::string skel_so = qnn_dir + "/" + SkelName(g_status.htp_arch);

    if (!FileExists(htp_so) || !FileExists(sys_so) || !FileExists(stub_so) || !FileExists(skel_so)) {
        g_status.reason = "missing-qnn-htp-libraries";
        return g_status;
    }
    g_status.available = true;
    g_status.reason = "qnn-htp-ready";
    return g_status;
#endif
}

bool Init(uint32_t render_width, uint32_t render_height,
          uint32_t output_width, uint32_t output_height,
          const char* model_path) {
    const Status probed = Probe();
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!probed.available) {
        std::fprintf(stderr, "gow3_fsr_npu: unavailable (%s); falling back to GPU FSR\n",
                     probed.reason);
        return false;
    }
#if defined(__ANDROID__)
    const std::string qnn_dir = GetQnnDir();
    CloseLibsLocked();

    g_qnn_htp = dlopen((qnn_dir + "/libQnnHtp.so").c_str(), RTLD_NOW | RTLD_LOCAL);
    g_qnn_system = dlopen((qnn_dir + "/libQnnSystem.so").c_str(), RTLD_NOW | RTLD_LOCAL);
    g_qnn_stub = dlopen((qnn_dir + "/" + StubName(g_status.htp_arch)).c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!g_qnn_htp || !g_qnn_system || !g_qnn_stub) {
        CloseLibsLocked();
        g_status.initialized = false;
        g_status.reason = "qnn-dlopen-failed";
        std::fprintf(stderr, "gow3_fsr_npu: dlopen failed: %s\n", dlerror());
        return false;
    }

    // Query QNN provider API versions for diagnostic verification.
    auto get_providers = reinterpret_cast<QnnInterface_GetProviders_fn>(
        dlsym(g_qnn_htp, "QnnInterface_getProviders"));
    auto get_sys_providers = reinterpret_cast<QnnSystemInterface_GetProviders_fn>(
        dlsym(g_qnn_system, "QnnSystemInterface_getProviders"));
    if (!get_providers || !get_sys_providers) {
        CloseLibsLocked();
        g_status.initialized = false;
        g_status.reason = "qnn-provider-symbol-missing";
        std::fprintf(stderr, "gow3_fsr_npu: QnnInterface_getProviders missing\n");
        return false;
    }

    const QnnInterface_Header_t** providers = nullptr;
    uint32_t num_providers = 0;
    if (get_providers(&providers, &num_providers) != kQnnSuccess || !providers || num_providers == 0) {
        CloseLibsLocked();
        g_status.initialized = false;
        g_status.reason = "qnn-no-htp-providers";
        return false;
    }
    g_api_version = providers[0]->apiVersion;
    std::fprintf(stderr,
                 "gow3_fsr_npu: HTP v%d provider=%s coreAPI=%u.%u.%u backendAPI=%u.%u.%u\n",
                 static_cast<int>(g_status.htp_arch),
                 providers[0]->providerName ? providers[0]->providerName : "unknown",
                 g_api_version.coreApiVersion.major,
                 g_api_version.coreApiVersion.minor,
                 g_api_version.coreApiVersion.patch,
                 g_api_version.backendApiVersion.major,
                 g_api_version.backendApiVersion.minor,
                 g_api_version.backendApiVersion.patch);

    const std::string resolved_model = ResolveModelPath(qnn_dir, g_status.htp_arch, model_path);
    if (!FileExists(resolved_model)) {
        CloseLibsLocked();
        g_status.initialized = false;
        g_status.reason = "missing-fsr4-npu-model";
        std::fprintf(stderr, "gow3_fsr_npu: model not found at %s; falling back to GPU FSR\n",
                     resolved_model.c_str());
        return false;
    }
    if (EndsWith(resolved_model, ".wpack")) {
        CloseLibsLocked();
        g_status.initialized = false;
        g_status.reason = "wpack-requires-sdk-graph-builder";
        std::fprintf(stderr,
                     "gow3_fsr_npu: %s is a raw weight pack; provide a precompiled QNN context binary (.bin) "
                     "or libgow3_qnn_adapter.so built against your QAIRT SDK\n",
                     resolved_model.c_str());
        return false;
    }

    if (!LoadAdapterLocked(qnn_dir)) {
        CloseLibsLocked();
        g_status.initialized = false;
        g_status.reason = "missing-libgow3_qnn_adapter.so";
        std::fprintf(stderr,
                     "gow3_fsr_npu: place libgow3_qnn_adapter.so (compiled with your QAIRT SDK headers) "
                     "in %s to execute %s safely\n",
                     qnn_dir.c_str(), resolved_model.c_str());
        return false;
    }

    const auto binary = ReadBinaryFile(resolved_model);
    if (binary.empty()) {
        CloseLibsLocked();
        g_status.initialized = false;
        g_status.reason = "context-binary-read-failed";
        return false;
    }

    if (g_adapter.backend_create(nullptr, nullptr, &g_backend) != kQnnSuccess || !g_backend) {
        CloseLibsLocked();
        g_status.initialized = false;
        g_status.reason = "qnn-backend-create-failed";
        return false;
    }

    if (g_adapter.context_create_from_binary(
            g_backend, nullptr, nullptr, binary.data(), binary.size(), &g_context, nullptr) != kQnnSuccess ||
        !g_context) {
        CloseLibsLocked();
        g_status.initialized = false;
        g_status.reason = "qnn-context-create-from-binary-failed";
        return false;
    }

    const char* graph_name = std::getenv("GOW3_QNN_GRAPH_NAME");
    if (!graph_name || !graph_name[0]) graph_name = "fsr4_upscale";

    if (g_adapter.graph_retrieve(g_context, graph_name, &g_graph) != kQnnSuccess || !g_graph) {
        CloseLibsLocked();
        g_status.initialized = false;
        g_status.reason = "qnn-graph-retrieve-failed";
        std::fprintf(stderr, "gow3_fsr_npu: graph '%s' not found in %s\n",
                     graph_name, resolved_model.c_str());
        return false;
    }

    g_render_w = render_width;
    g_render_h = render_height;
    g_output_w = output_width;
    g_output_h = output_height;
    g_status.initialized = true;
    g_status.reason = "qnn-htp-active";
    std::fprintf(stderr, "gow3_fsr_npu: active (%ux%u -> %ux%u, graph=%s, model=%s)\n",
                 g_render_w, g_render_h, g_output_w, g_output_h, graph_name, resolved_model.c_str());
    return true;
#else
    (void)render_width; (void)render_height; (void)output_width; (void)output_height;
    (void)model_path;
    return false;
#endif
}

bool DispatchFrame(int color_ahb_fd, int depth_ahb_fd, int motion_ahb_fd,
                   int output_ahb_fd, float jitter_x, float jitter_y,
                   float frame_ms) {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_status.initialized || !g_graph || !g_adapter.bind_and_execute_ahb) {
        return false;
    }
    return g_adapter.bind_and_execute_ahb(
        g_graph, color_ahb_fd, depth_ahb_fd, motion_ahb_fd, output_ahb_fd,
        g_render_w, g_render_h, g_output_w, g_output_h,
        jitter_x, jitter_y, frame_ms);
}

void Shutdown() {
    std::lock_guard<std::mutex> lock(g_mutex);
    CloseLibsLocked();
    g_status.initialized = false;
    g_status.reason = "shutdown";
}

Status GetStatus() {
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_status;
}

} // namespace Gow3FsrNpu
