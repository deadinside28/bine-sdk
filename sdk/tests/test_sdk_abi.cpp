// SPDX-FileCopyrightText: Copyright 2026 bine contributors
// SPDX-License-Identifier: 0BSD
//
// C++20 ABI & reverse-order joint-header inclusion test for all 7 bine-sdk headers.
#ifdef BINE_HAVE_VULKAN_HEADERS
#include <bine/frame_pipeline_sdk.h>
#include <bine/upscaler_backend_abi.h>
#endif
#include <bine/frame_plugin.h>
#include <bine/shader_frontend_abi.h>
#include <bine/frontend.h>
#include <bine/sdk.h>
#include <bine/mod_api.h>
#include <bine/dev_inspector.h>
#include <bine/dev_module.h>
#include <bine/base.h>

#include <cstdio>

static_assert(sizeof(BineLogSink) == 32u);
static_assert(sizeof(BineEnvOps) == 72u);
static_assert(sizeof(BineGuestMemoryOps) == 264u);
static_assert(sizeof(BineGameHints) == 232u);
static_assert(sizeof(BineModHostOps) == 192u);
static_assert(sizeof(BineCommandSink) == 64u);
static_assert(sizeof(BineRuntimeServices) == 200u);
static_assert(sizeof(BineHostSystemOps) == 136u);
static_assert(sizeof(BineCoreApi) == 128u);
static_assert(sizeof(BineFrontendImageDesc) == 48u);
static_assert(sizeof(BineFrontendModule) == 120u);
static_assert(sizeof(BineShaderRegBankDesc) == 24u);
static_assert(sizeof(BineShaderRegisterModel) == 216u);
static_assert(sizeof(BineShaderResourceDesc) == 56u);
static_assert(sizeof(BineShaderStageDesc) == 272u);
static_assert(sizeof(BineShaderArchiveScanCallbacks) == 32u);
static_assert(sizeof(BineShaderFrontendVtable) == 56u);

static_assert(sizeof(BineModApiInfo) == 16u);
static_assert(sizeof(BineDrawSemanticInfo) == 48u);
static_assert(sizeof(BineFrameImage) == 56u);
static_assert(sizeof(BineUpscalerInputs) == 664u);
static_assert(sizeof(BineUpscalerDispatchDesc) == 784u);
static_assert(sizeof(BineRtDenoiserInputs) == 496u);
static_assert(sizeof(BineRtDenoiserDispatchDesc) == 600u);
static_assert(sizeof(BineFrameGenInputs) == 448u);
static_assert(sizeof(BineFrameGenDispatchDesc) == 536u);
static_assert(sizeof(BineFramePluginCaps) == 40u);
static_assert(sizeof(BineFrameHostInfo) == 96u);
static_assert(sizeof(BineFramePluginVtable) == 72u);

int main() {
    BineFramePluginCaps caps{};
    bine_frame_plugin_caps_vtable_init(&caps);
    if (caps.abi_version != BINE_FRAME_PLUGIN_ABI_VERSION) {
        return 1;
    }
    std::printf("bine_sdk_abi_cxx_test (C++20): OK\n");
    return 0;
}
