// SPDX-License-Identifier: GPL-2.0-or-later
// Reference QAIRT 2.47/2.48 adapter library: libgow3_qnn_adapter.so
// Compile separately with your local Qualcomm QAIRT SDK headers (QNN/include)
// and Android NDK (aarch64-linux-android30), then place the resulting .so in
// files/gow3port/arm64/qnn/libgow3_qnn_adapter.so on the phone.
//
// Example build command:
//   $NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android30-clang++ \
//     -std=c++17 -O2 -fPIC -shared -I"$QAIRT_ROOT/include/QNN" \
//     gow3_qnn_adapter.cpp -ldl -llog -o libgow3_qnn_adapter.so

#include <QNN/QnnBackend.h>
#include <QNN/QnnContext.h>
#include <QNN/QnnGraph.h>
#include <QNN/QnnInterface.h>
#include <QNN/QnnMem.h>
#include <QNN/QnnTensor.h>

#include <dlfcn.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {

const QNN_INTERFACE_VER_TYPE* g_qnn = nullptr;
Qnn_ContextHandle_t g_context = nullptr;

// k1h_a intermediate-feature graph metadata (nf4_k1h.bin):
// UFIXED_POINT_8 NHWC, scale=1.0, offset=-128, x [1,540,480,32] -> k1 [1,540,480,32]
constexpr uint32_t kK1hDim[4] = {1u, 540u, 480u, 32u};

std::string ResolveHtpLibPath() {
#if defined(__ANDROID__) || defined(__linux__)
    Dl_info info{};
    if (dladdr(reinterpret_cast<void*>(&ResolveHtpLibPath), &info) && info.dli_fname) {
        const std::string self(info.dli_fname);
        const auto slash = self.rfind('/');
        if (slash != std::string::npos) {
            return self.substr(0, slash) + "/libQnnHtp.so";
        }
    }
#endif
    return "libQnnHtp.so";
}

bool EnsureInterface() {
    if (g_qnn) return true;
    const std::string path = ResolveHtpLibPath();
    void* lib = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!lib && path != "libQnnHtp.so") {
        lib = dlopen("libQnnHtp.so", RTLD_NOW | RTLD_LOCAL);
    }
    if (!lib) {
        std::fprintf(stderr, "gow3_qnn_adapter: dlopen libQnnHtp.so failed: %s\n", dlerror());
        return false;
    }
    using GetProviders_t = Qnn_ErrorHandle_t (*)(const QnnInterface_t***, uint32_t*);
    auto get_providers = reinterpret_cast<GetProviders_t>(dlsym(lib, "QnnInterface_getProviders"));
    if (!get_providers) return false;
    const QnnInterface_t** providers = nullptr;
    uint32_t count = 0;
    if (get_providers(&providers, &count) != QNN_SUCCESS || !providers || count == 0) {
        return false;
    }
    g_qnn = &providers[0]->QNN_INTERFACE_VER_NAME;
    return true;
}

bool RegisterFd(Qnn_ContextHandle_t ctx, int fd, Qnn_MemHandle_t* out_handle) {
    if (!g_qnn || !g_qnn->memRegister || !ctx || fd < 0 || !out_handle) {
        return false;
    }
    uint32_t dims[4] = {kK1hDim[0], kK1hDim[1], kK1hDim[2], kK1hDim[3]};
    Qnn_MemDescriptor_t desc = QNN_MEM_DESCRIPTOR_INIT;
    desc.memShape.numDim = 4;
    desc.memShape.dimSize = dims;
    desc.memShape.shapeConfig = nullptr;
    desc.dataType = QNN_DATATYPE_UFIXED_POINT_8;

    // Prefer DMA-BUF on modern Android kernels / QAIRT 2.47; fall back to ION.
    desc.memType = QNN_MEM_TYPE_DMA_BUF;
    desc.dmaBufInfo.fd = fd;
    desc.dmaBufInfo.data = nullptr;
    if (g_qnn->memRegister(ctx, &desc, 1, out_handle) == QNN_SUCCESS && *out_handle) {
        return true;
    }
    desc.memType = QNN_MEM_TYPE_ION;
    desc.ionInfo.fd = fd;
    return g_qnn->memRegister(ctx, &desc, 1, out_handle) == QNN_SUCCESS && *out_handle;
}

Qnn_Tensor_t MakeFeatureTensor(const char* name, Qnn_TensorType_t type, Qnn_MemHandle_t mem) {
    static uint32_t dims[4] = {kK1hDim[0], kK1hDim[1], kK1hDim[2], kK1hDim[3]};
    Qnn_Tensor_t t = QNN_TENSOR_INIT;
    t.version = QNN_TENSOR_VERSION_1;
    t.v1.name = name;
    t.v1.type = type;
    t.v1.dataFormat = QNN_TENSOR_DATA_FORMAT_FLAT_BUFFER;
    t.v1.dataType = QNN_DATATYPE_UFIXED_POINT_8;
    t.v1.quantizeParams.encodingDefinition = QNN_DEFINITION_DEFINED;
    t.v1.quantizeParams.quantizationEncoding = QNN_QUANTIZATION_ENCODING_SCALE_OFFSET;
    t.v1.quantizeParams.scaleOffsetEncoding.scale = 1.0f;
    t.v1.quantizeParams.scaleOffsetEncoding.offset = -128;
    t.v1.rank = 4;
    t.v1.dimensions = dims;
    t.v1.memType = QNN_TENSORMEMTYPE_MEMHANDLE;
    t.v1.memHandle = mem;
    return t;
}

} // namespace

extern "C" {

Qnn_ErrorHandle_t gow3_qnn_backend_create(
    Qnn_LogHandle_t logger, const void** config, Qnn_BackendHandle_t* backend) {
    if (!EnsureInterface()) return QNN_COMMON_ERROR_PLATFORM_NOT_SUPPORTED;
    return g_qnn->backendCreate(
        logger, reinterpret_cast<const QnnBackend_Config_t**>(config), backend);
}

Qnn_ErrorHandle_t gow3_qnn_backend_free(Qnn_BackendHandle_t backend) {
    if (!EnsureInterface()) return QNN_COMMON_ERROR_PLATFORM_NOT_SUPPORTED;
    return g_qnn->backendFree(backend);
}

Qnn_ErrorHandle_t gow3_qnn_context_create_from_binary(
    Qnn_BackendHandle_t backend, Qnn_DeviceHandle_t device, const void** config,
    const void* binary_buffer, uint64_t binary_size,
    Qnn_ContextHandle_t* context, Qnn_ProfileHandle_t profile) {
    if (!EnsureInterface()) return QNN_COMMON_ERROR_PLATFORM_NOT_SUPPORTED;
    const Qnn_ErrorHandle_t err = g_qnn->contextCreateFromBinary(
        backend, device, reinterpret_cast<const QnnContext_Config_t**>(config),
        binary_buffer, binary_size, context, profile);
    if (err == QNN_SUCCESS && context) {
        g_context = *context;
    }
    return err;
}

Qnn_ErrorHandle_t gow3_qnn_context_free(
    Qnn_ContextHandle_t context, Qnn_ProfileHandle_t profile) {
    if (!EnsureInterface()) return QNN_COMMON_ERROR_PLATFORM_NOT_SUPPORTED;
    if (context == g_context) {
        g_context = nullptr;
    }
    return g_qnn->contextFree(context, profile);
}

Qnn_ErrorHandle_t gow3_qnn_graph_retrieve(
    Qnn_ContextHandle_t context, const char* graph_name, Qnn_GraphHandle_t* graph) {
    if (!EnsureInterface()) return QNN_COMMON_ERROR_PLATFORM_NOT_SUPPORTED;
    if (!graph_name || !graph_name[0]) return QNN_COMMON_ERROR_INVALID_ARGUMENT;

    Qnn_ErrorHandle_t err = g_qnn->graphRetrieve(context, graph_name, graph);
    if (err == QNN_SUCCESS || !graph) return err;

    // The Vela FSR4 NPU context binaries (fsr4_lite_v79.bin / fsr4_lite_v81.bin)
    // were compiled with the internal graph name "k1h_a", while GOW3's default
    // graph name is "fsr4_upscale". Map the canonical name transparently so
    // Init() succeeds without requiring GOW3_QNN_GRAPH_NAME to be set.
    if (std::string(graph_name) == "fsr4_upscale") {
        Qnn_ErrorHandle_t fallback = g_qnn->graphRetrieve(context, "k1h_a", graph);
        if (fallback == QNN_SUCCESS) {
            std::fprintf(stderr,
                         "gow3_qnn_adapter: graph 'fsr4_upscale' mapped to 'k1h_a'\n");
            return fallback;
        }
    }
    return err;
}

Qnn_ErrorHandle_t gow3_qnn_graph_execute(
    Qnn_GraphHandle_t graph, const void* inputs, uint32_t num_inputs,
    void* outputs, uint32_t num_outputs, Qnn_ProfileHandle_t profile,
    Qnn_SignalHandle_t signal) {
    if (!EnsureInterface()) return QNN_COMMON_ERROR_PLATFORM_NOT_SUPPORTED;
    return g_qnn->graphExecute(
        graph,
        reinterpret_cast<const Qnn_Tensor_t*>(inputs), num_inputs,
        reinterpret_cast<Qnn_Tensor_t*>(outputs), num_outputs,
        profile, signal);
}

// Replace the tensor names/quantization parameters below to match your
// compiled FSR 4 INT8 context binary (e.g. from qnn-context-binary-generator).
bool gow3_qnn_bind_and_execute_ahb(
    Qnn_GraphHandle_t graph,
    int color_fd, int depth_fd, int motion_fd, int output_fd,
    uint32_t in_w, uint32_t in_h, uint32_t out_w, uint32_t out_h,
    float jitter_x, float jitter_y, float frame_ms) {
    if (!EnsureInterface() || !graph || !g_context || !g_qnn->memRegister ||
        !g_qnn->memDeRegister || !g_qnn->graphExecute) {
        return false;
    }
    (void)depth_fd; (void)motion_fd;
    (void)in_w; (void)in_h; (void)out_w; (void)out_h;
    (void)jitter_x; (void)jitter_y; (void)frame_ms;

    // The shipped fsr4_lite_v79.bin / fsr4_lite_v81.bin are Vela's k1h_a
    // intermediate-feature graphs: UFIXED_POINT_8 NHWC, scale 1.0, offset -128,
    // input x [1,540,480,32] -> output k1 [1,540,480,32] (1080p Performance).
    // Callers must supply quantized 32-channel feature buffers produced by the
    // matching pre/post Vulkan shaders and opt in with GOW3_QNN_FEATURE_TENSORS=1.
    const char* opt_in = std::getenv("GOW3_QNN_FEATURE_TENSORS");
    if (!opt_in || std::strcmp(opt_in, "1") != 0) {
        return false;
    }
    if (color_fd < 0 || output_fd < 0) {
        return false;
    }

    Qnn_MemHandle_t in_mem = nullptr;
    Qnn_MemHandle_t out_mem = nullptr;
    if (!RegisterFd(g_context, color_fd, &in_mem)) {
        return false;
    }
    if (!RegisterFd(g_context, output_fd, &out_mem)) {
        g_qnn->memDeRegister(&in_mem, 1);
        return false;
    }

    const char* in_name = std::getenv("GOW3_QNN_INPUT_TENSOR");
    if (!in_name || !in_name[0]) in_name = "x";
    const char* out_name = std::getenv("GOW3_QNN_OUTPUT_TENSOR");
    if (!out_name || !out_name[0]) out_name = "k1";

    Qnn_Tensor_t input = MakeFeatureTensor(in_name, QNN_TENSOR_TYPE_APP_WRITE, in_mem);
    Qnn_Tensor_t output = MakeFeatureTensor(out_name, QNN_TENSOR_TYPE_APP_READ, out_mem);

    const Qnn_ErrorHandle_t err =
        g_qnn->graphExecute(graph, &input, 1, &output, 1, nullptr, nullptr);

    Qnn_MemHandle_t handles[2] = {in_mem, out_mem};
    g_qnn->memDeRegister(handles, 2);
    return err == QNN_SUCCESS;
}

} // extern "C"
