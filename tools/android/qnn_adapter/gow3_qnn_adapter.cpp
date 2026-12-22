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
#include <QNN/QnnTensor.h>

#include <dlfcn.h>
#include <cstdint>
#include <cstdio>

namespace {

const QNN_INTERFACE_VER_TYPE* g_qnn = nullptr;

bool EnsureInterface() {
    if (g_qnn) return true;
    void* lib = dlopen("libQnnHtp.so", RTLD_NOW | RTLD_LOCAL);
    if (!lib) return false;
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
    return g_qnn->contextCreateFromBinary(
        backend, device, reinterpret_cast<const QnnContext_Config_t**>(config),
        binary_buffer, binary_size, context, profile);
}

Qnn_ErrorHandle_t gow3_qnn_context_free(
    Qnn_ContextHandle_t context, Qnn_ProfileHandle_t profile) {
    if (!EnsureInterface()) return QNN_COMMON_ERROR_PLATFORM_NOT_SUPPORTED;
    return g_qnn->contextFree(context, profile);
}

Qnn_ErrorHandle_t gow3_qnn_graph_retrieve(
    Qnn_ContextHandle_t context, const char* graph_name, Qnn_GraphHandle_t* graph) {
    if (!EnsureInterface()) return QNN_COMMON_ERROR_PLATFORM_NOT_SUPPORTED;
    return g_qnn->graphRetrieve(context, graph_name, graph);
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
    if (!EnsureInterface() || !graph) return false;
    (void)color_fd; (void)depth_fd; (void)motion_fd; (void)output_fd;
    (void)in_w; (void)in_h; (void)out_w; (void)out_h;
    (void)jitter_x; (void)jitter_y; (void)frame_ms;

    // TODO: Map AHardwareBuffer fds with g_qnn->memRegister (QNN_MEM_TYPE_ION /
    // QNN_MEM_TYPE_CUSTOM), bind input/output Qnn_Tensor_t descriptors using the
    // exact tensor IDs, dimensions, and SFIXED_POINT_8/UFIXED_POINT_8 encodings
    // emitted by your FSR 4 model, then call g_qnn->graphExecute(...).
    return false;
}

} // extern "C"
