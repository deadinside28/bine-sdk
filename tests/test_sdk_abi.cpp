// SPDX-FileCopyrightText: Copyright 2026 bine contributors
// SPDX-License-Identifier: 0BSD
//
// C++20 ABI & reverse-order joint-header inclusion test for all 10 bine-sdk headers.
#ifdef BINE_HAVE_VULKAN_HEADERS
#include <bine/frame_pipeline_sdk.h>
#include <bine/upscaler_backend_abi.h>
#endif
#include <bine/frame_plugin.h>
#include <bine/shader_frontend_abi.h>
#include <bine/frontend.h>
#include <bine/gpu_upscale_abi.h>
#include <bine/sdk.h>
#include <bine/mod_api.h>
#include <bine/dev_inspector.h>
#include <bine/dev_module.h>
#include <bine/base.h>

#include <cstdio>
#include <type_traits>

static_assert(sizeof(BineLogSink) == 32u);
static_assert(sizeof(BineEnvOps) == 72u);
static_assert(sizeof(BineGuestMemoryOps) == 264u);
static_assert(sizeof(BineGameHints) == 232u);
static_assert(sizeof(BineModHostOps) == 192u);
static_assert(sizeof(BineCommandSink) == 64u);
static_assert(sizeof(BineRuntimeServices) == 200u);
static_assert(sizeof(BineHostSystemOps) == 136u);
static_assert(sizeof(BineCoreApi) == 232u);
static_assert(sizeof(BineCoherenceOps) == 128u);
static_assert(sizeof(BineTelemetryOps) == 168u);
static_assert(sizeof(BineSettingsOps) == 264u);
static_assert(sizeof(BineReadyOps) == 440u);
static_assert(sizeof(BineReadyUntrappedEntry) == 40u);
static_assert(sizeof(BineGvdSpanInfo) == 64u);
static_assert(sizeof(BineGameVkDirectOps) == 472u);
static_assert(sizeof(BineRenderHostOps) == 744u);
static_assert(sizeof(BineGpuHostApi) == 464u);
static_assert(sizeof(BineReadyShadowOps) == 40u);
static_assert(sizeof(BineFrontendUiHooks) == 64u);
static_assert(sizeof(BinePs4RuntimeOps) == 112u);
static_assert(sizeof(BineCfgFlowInst) == 112u);
static_assert(sizeof(BineCfgEdge) == 8u);
static_assert(sizeof(BineCfgBlockInfo) == 32u);
static_assert(sizeof(BineCfgTreeSummary) == 24u);
static_assert(sizeof(BineCfgExecLiftStats) == 48u);
static_assert(sizeof(BineShaderValueInfo) == 24u);
static_assert(sizeof(BineShaderMemInfo) == 60u);
static_assert(sizeof(BineShaderInstInfo) == 32u);
static_assert(sizeof(BineShaderPhiInfo) == 24u);
static_assert(sizeof(BineShaderIrBlockInfo) == 32u);
static_assert(sizeof(BineShaderIrUse) == 16u);
static_assert(sizeof(BineShaderIrStats) == 64u);
static_assert(sizeof(BineShaderMotionPlan) == 48u);
static_assert(sizeof(BineShaderUpscaleHints) == 40u);
static_assert(sizeof(BineShaderResourceBinding) == 80u);
static_assert(sizeof(BineShaderStageInputAttr) == 48u);
static_assert(sizeof(BineShaderStageOutputAttr) == 16u);
static_assert(sizeof(BineShaderSystemValueBinding) == 8u);
static_assert(sizeof(BineShaderFloatControls) == 12u);
static_assert(sizeof(BineShaderBindlessLayout) == 176u);
static_assert(sizeof(BineShaderTableLayout) == 44u);
static_assert(sizeof(BineGplStateCacheKey) == 32u);
static_assert(sizeof(BineSpirvModuleOps) == 160u);
static_assert(sizeof(BineSpirvBuilderOps) == 752u);
static_assert(offsetof(BineSpirvCustomEmitterVtable, try_read_clip_plane_word) == 272u);
static_assert(sizeof(BineSpirvEmitOptions) == 88u);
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
/* Hard signature check on every C++ compiler, including MSVC, where the C
 * test's incompatible-pointer diagnostic is not promoted to an error. */
static_assert(std::is_same_v<decltype(&BineQueryDrawSemantics),
                             uint32_t (*)(uint64_t, uint64_t, BineDrawSemanticInfo *)>);
static_assert(sizeof(BineDevHostApi) == 32u);
static_assert(sizeof(BineFrameImage) == 56u);
static_assert(sizeof(BineUpscalerInputs) == 664u);
static_assert(sizeof(BineUpscalerDispatchDesc) == 840u);
static_assert(sizeof(BineRtDenoiserInputs) == 496u);
static_assert(sizeof(BineRtDenoiserDispatchDesc) == 600u);
static_assert(sizeof(BineFrameGenInputs) == 448u);
static_assert(sizeof(BineFrameGenDispatchDesc) == 536u);
static_assert(sizeof(BineFramePluginCaps) == 40u);
static_assert(sizeof(BineFramePluginVkExtensions) == 32u);
static_assert(sizeof(BineFrameHostInfo) == 96u);
static_assert(sizeof(BineFramePluginVtable) == 80u);
#ifdef BINE_HAVE_VULKAN_HEADERS
static_assert(sizeof(bine_upscaler_host_v1_t) == 80u);
static_assert(sizeof(bine_upscaler_backend_v1_t) == 48u);
static_assert(sizeof(bine_frame_host_v1_t) == 96u);
#endif

static_assert(sizeof(BineUpscaleSyncOps) == 160u);
static_assert(sizeof(BineUpscaleImageDesc) == 48u);
static_assert(sizeof(BineDlssFeatureDesc) == 32u);
static_assert(sizeof(BineDlssEvalDesc) == 224u);
static_assert(sizeof(BineDlssFrameGenDesc) == 32u);
static_assert(sizeof(BineDlssFrameGenEvalDesc) == 528u);
static_assert(sizeof(BineFsr411Config) == 40u);
static_assert(sizeof(BineFsr411FrameDesc) == 248u);
static_assert(sizeof(BineFsr4FrameDesc) == 264u);
static_assert(sizeof(BineFgAmdFrameDesc) == 344u);
static_assert(sizeof(BineVbaoAoPassDesc) == 256u);
static_assert(sizeof(BineVbaoDebugViewDesc) == 120u);
static_assert(sizeof(BineCameraPoseDesc) == 128u);
static_assert(sizeof(BineCameraMotionRecordDesc) == 48u);
static_assert(sizeof(BineCameraOverlayDesc) == 48u);
static_assert(sizeof(BineUpscaleStageHints) == 48u);
static_assert(sizeof(BineUpscaleDrawStateDesc) == 24u);
static_assert(sizeof(BineObjectMotionConfig) == 40u);
static_assert(sizeof(BineObjectMotionDrawDesc) == 112u);
static_assert(sizeof(BineObjectMotionTargetOut) == 40u);
static_assert(sizeof(BineSceneNativeImageDesc) == 72u);
static_assert(sizeof(BineSceneViewDesc) == 40u);
static_assert(sizeof(BineSceneTargetOut) == 40u);
static_assert(sizeof(BineFrameGenSceneDesc) == 432u);
static_assert(sizeof(BineFrameGenOutputDesc) == 88u);
static_assert(sizeof(BineUpscalerConfig) == 40u);
static_assert(sizeof(BineUpscalerRuntimeParams) == 64u);
static_assert(sizeof(BineUpscalerHdrRunDesc) == 192u);
static_assert(sizeof(BineUpscalerScaledRunDesc) == 208u);
static_assert(sizeof(BineUpscalerUiOnlyDesc) == 128u);
static_assert(sizeof(BineDumpImageDesc) == 48u);
static_assert(sizeof(BineImageDiffImageDesc) == 32u);
static_assert(sizeof(BineImageDiffMetrics) == 64u);
static_assert(sizeof(BineCapHeaderDesc) == 32u);
static_assert(sizeof(BineCapRecordDesc) == 112u);
static_assert(sizeof(BineTraceHeaderDesc) == 32u);
static_assert(sizeof(BineTraceEnvDesc) == 56u);
static_assert(sizeof(BineTraceFrameDesc) == 88u);
static_assert(sizeof(BineTraceRefImageDesc) == 56u);
static_assert(sizeof(BineTraceFileDesc) == 48u);
static_assert(sizeof(BineFsr4StatusOut) == 48u);
static_assert(sizeof(BineFrameGenStatusOut) == 56u);
static_assert(sizeof(BineUpscalerStatusOut) == 64u);
static_assert(sizeof(BineGpuUpscaleApi) == 1512u);

int main() {
    BineFramePluginCaps caps{};
    bine_frame_plugin_caps_vtable_init(&caps);
    if (caps.abi_version != BINE_FRAME_PLUGIN_ABI_VERSION) {
        return 1;
    }
    std::printf("bine_sdk_abi_cxx_test (C++20): OK\n");
    return 0;
}
