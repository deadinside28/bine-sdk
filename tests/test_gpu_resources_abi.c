/* SPDX-FileCopyrightText: Copyright 2026 bine contributors
 * SPDX-License-Identifier: 0BSD
 *
 * Standalone C99 ABI layout, versioning, frozen frontend check, and joint-header compatibility
 * test for `include/bine/gpu_resources_abi.h`.
 */
#include <bine/sdk.h>
#include <bine/gpu_resources_abi.h>
#include <bine/frame_plugin.h>
#ifdef BINE_HAVE_VULKAN_HEADERS
#include <vulkan/vulkan.h>
#include <bine/frame_pipeline_sdk.h>
#include <bine/upscaler_backend_abi.h>
#endif

#include <stdio.h>

static int verify_gpu_resources_abi_init_and_layouts(void) {
    BineGpuTickOps tick_ops;
    BineGpuChunkEpochConfig ce_cfg;
    BineGpuChunkEpochOps ce_ops;
    BineGpuChunkEpochSharedState ce_shared;
    BineGpuPageWatchConfig pw_cfg;
    BineGpuPageWatchOps pw_ops;
    BineGpuDirtyTrackerConfig dt_cfg;
    BineGpuBufferConfig buf_cfg;
    BineGpuExternalBufferConfig ext_buf_cfg;
    BineGpuBufferState buf_state;
    BineGpuStreamBufferConfig stream_cfg;
    BineGpuStreamMapResult stream_map;
    BineGpuFaultBufferConfig fault_cfg;
    BineGpuImagePolicyConfig img_pol;
    BineGpuImageSparesConfig spares_cfg;
    BineGpuHostImageConfig host_img_cfg;
    BineGpuHostImageState host_img_state;
    BineGpuImageSetupQuery setup_q;
    BineGpuImageSetupResult setup_r;
    BineGpuImageBarrier barrier;
    BineGpuImageLayoutConfig layout_cfg;
    BineGpuImageViewConfig view_cfg;
    BineGpuImageViewState view_state;
    BineGpuSamplerConfig samp_cfg;
    BineGpuComputeTilerDispatch tiler_disp;
    BineGpuViewTraceInfo vt_info;
    BineGpuViewTraceLookup vt_lookup;
    BineGpuTexReplaceConfig tr_cfg;
    BineGpuTexReplaceKey tr_key;
    BineGpuReplacedTextureView tr_view;
    BineGpuResourcesApi res_api;

    /* Frozen frontend ABI invariant (`BineCoreApi == 232` bytes). */
    BINE_STATIC_ASSERT(sizeof(BineCoreApi) == 232u, "Frozen BineCoreApi size changed!");

    /* Compile-time signature check without ODR-referencing `bine_gpu_resources_get_api`. */
    BINE_STATIC_ASSERT(
        sizeof(((BineGpuResourcesGetApiFn)0 == &bine_gpu_resources_get_api) ? 1 : 0) ==
            sizeof(int),
        "bine_gpu_resources_get_api signature mismatch");

    bine_gpu_tick_ops_init(&tick_ops);
    bine_gpu_chunk_epoch_config_init(&ce_cfg);
    bine_gpu_chunk_epoch_ops_init(&ce_ops);
    bine_gpu_chunk_epoch_shared_state_init(&ce_shared);
    if (tick_ops.struct_size != 40u || ce_cfg.struct_size != 32u || ce_ops.struct_size != 24u ||
        ce_shared.struct_size != 64u || ce_cfg.mode != (uint32_t)BINE_GPU_CHUNK_EPOCH_ON ||
        ce_cfg.gate_enabled != 1u || ce_shared.trap_change_epoch != 1u) {
        fprintf(stderr, "ChunkEpoch / TickOps init mismatch\n");
        return 1;
    }

    bine_gpu_page_watch_config_init(&pw_cfg);
    bine_gpu_page_watch_ops_init(&pw_ops);
    bine_gpu_dirty_tracker_config_init(&dt_cfg);
    if (pw_cfg.struct_size != 24u || pw_cfg.image_traps_mode != -1 ||
        pw_cfg.fast_writer_faults != 1u || pw_ops.struct_size != 40u ||
        dt_cfg.struct_size != 40u || dt_cfg.lock_free_upload_check != 1u ||
        dt_cfg.early_exit_enabled != 1u) {
        fprintf(stderr, "PageWatch / DirtyTracker init mismatch\n");
        return 1;
    }

    bine_gpu_buffer_config_init(&buf_cfg);
    bine_gpu_external_buffer_config_init(&ext_buf_cfg);
    bine_gpu_buffer_state_init(&buf_state);
    bine_gpu_stream_buffer_config_init(&stream_cfg);
    bine_gpu_stream_map_result_init(&stream_map);
    bine_gpu_fault_buffer_config_init(&fault_cfg);
    if (buf_cfg.struct_size != 64u || ext_buf_cfg.struct_size != 48u ||
        buf_state.struct_size != 64u || stream_cfg.struct_size != 64u ||
        stream_cfg.tick_ops.struct_size != 40u || stream_map.struct_size != 48u ||
        fault_cfg.struct_size != 32u || fault_cfg.page_bits != 12u ||
        fault_cfg.max_faults != 1024u) {
        fprintf(stderr, "Buffer / Stream / Fault init mismatch\n");
        return 1;
    }

    bine_gpu_image_policy_config_init(&img_pol);
    bine_gpu_image_spares_config_init(&spares_cfg);
    bine_gpu_host_image_config_init(&host_img_cfg);
    bine_gpu_host_image_state_init(&host_img_state);
    bine_gpu_image_setup_query_init(&setup_q);
    bine_gpu_image_setup_result_init(&setup_r);
    bine_gpu_image_barrier_init(&barrier);
    bine_gpu_image_layout_config_init(&layout_cfg);
    bine_gpu_image_view_config_init(&view_cfg);
    bine_gpu_image_view_state_init(&view_state);
    bine_gpu_sampler_config_init(&samp_cfg);
    bine_gpu_compute_tiler_dispatch_init(&tiler_disp);
    if (img_pol.struct_size != 40u || img_pol.vma_dedicated_bytes != (4ull << 20) ||
        img_pol.recycle_limit_bytes != (256ull << 20) || spares_cfg.struct_size != 64u ||
        spares_cfg.enabled != -1 || host_img_cfg.struct_size != 96u ||
        host_img_cfg.samples != 1u || host_img_state.struct_size != 56u ||
        setup_q.struct_size != 32u || setup_r.struct_size != 40u ||
        barrier.struct_size != 80u || layout_cfg.struct_size != 40u ||
        view_cfg.struct_size != 88u || view_state.struct_size != 32u ||
        samp_cfg.struct_size != 80u || tiler_disp.struct_size != 128u) {
        fprintf(stderr, "Texture / View / Sampler / Tiler init mismatch\n");
        return 1;
    }

    bine_gpu_view_trace_info_init(&vt_info);
    bine_gpu_view_trace_lookup_init(&vt_lookup);
    bine_gpu_tex_replace_config_init(&tr_cfg);
    bine_gpu_tex_replace_key_init(&tr_key);
    bine_gpu_replaced_texture_view_init(&tr_view);
    if (vt_info.struct_size != 88u || vt_lookup.struct_size != 112u ||
        vt_lookup.info.struct_size != 88u || tr_cfg.struct_size != 48u ||
        tr_cfg.replace_enabled != -1 || tr_key.struct_size != 32u ||
        tr_view.struct_size != 64u) {
        fprintf(stderr, "ViewTrace / TexReplace init mismatch\n");
        return 1;
    }

    bine_gpu_resources_api_init(&res_api);
    if (res_api.struct_size != 728u || bine_gpu_resources_api_usable(&res_api) != 0) {
        fprintf(stderr, "BineGpuResourcesApi usability guard mismatch\n");
        return 1;
    }

#ifdef BINE_HAVE_VULKAN_HEADERS
    /* Verify zero-cast type identity with native `<vulkan/vulkan.h>` handles. */
    {
        VkBuffer native_buf = VK_NULL_HANDLE;
        VkImage native_img = VK_NULL_HANDLE;
        VkImageView native_view = VK_NULL_HANDLE;
        VkSampler native_samp = VK_NULL_HANDLE;
        buf_state.vk_buffer = native_buf;
        host_img_state.vk_image = native_img;
        view_state.vk_image_view = native_view;
        if (buf_state.vk_buffer != native_buf || host_img_state.vk_image != native_img ||
            view_state.vk_image_view != native_view || (BineGpuVkSampler)native_samp != native_samp) {
            fprintf(stderr, "Vulkan handle assignment mismatch\n");
            return 1;
        }
    }
#endif

    return 0;
}

int main(void) {
    if (verify_gpu_resources_abi_init_and_layouts() != 0) {
        return 1;
    }
    printf("bine_gpu_resources_abi_test (C99): OK\n");
    return 0;
}
