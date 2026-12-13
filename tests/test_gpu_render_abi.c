/* SPDX-FileCopyrightText: Copyright 2026 bine contributors
 * SPDX-License-Identifier: 0BSD
 *
 * Standalone C99 ABI layout, versioning, frozen frontend check, and joint-header compatibility
 * test for `include/bine/gpu_render_abi.h`.
 */
#include <bine/sdk.h>
#include <bine/gpu_render_abi.h>
#include <bine/frame_plugin.h>
#ifdef BINE_HAVE_VULKAN_HEADERS
#include <vulkan/vulkan.h>
#include <bine/frame_pipeline_sdk.h>
#include <bine/upscaler_backend_abi.h>
#endif

#include <stdio.h>

static int verify_gpu_render_abi_init_and_layouts(void) {
    BineGpuSubmitCoalescerConfig coal_cfg;
    BineGpuBoundaryInputs bnd_in;
    BineGpuFlushDecision flush_dec;
    BineGpuSubmitSyncConfig sync_cfg;
    BineGpuSemaphoreValue sem_val;
    BineGpuLowLatencyStatus ll_st;
    BineGpuLatencySnapshot lat_snap;
    BineGpuDirectBatchMeta batch_meta;
    BineGpuDirectSubmitHooks ds_hooks;
    BineGpuDirectSubmitStats ds_stats;
    BineGpuSecondaryPassFormats sec_fmt;
    BineGpuGameSecondariesCounters sec_cnt;
    BineGpuBreadcrumbsViewLookup bc_lk;
    BineGpuBreadcrumbsConfig bc_cfg;
    BineGpuPassTrace pass_tr;
    BineGpuCrumb crumb;
    BineGpuBindlessConfig bl_cfg;
    BineGpuGplConfig gpl_cfg;
    BineGpuGplCacheKey gpl_ck;
    BineGpuGplVertexInputKey vi_k;
    BineGpuGplPreRasterKey pr_k;
    BineGpuGplPreRasterDesc pr_d;
    BineGpuGplFragmentShaderKey fs_k;
    BineGpuGplFragmentShaderDesc fs_d;
    BineGpuGplFragmentOutputKey fo_k;
    BineGpuGplFragmentOutputDesc fo_d;
    BineGpuGplFullPipelineKey full_k;
    BineGpuGplPipelineStateEntry pstate_e;
    BineGpuGplSpirvEntry spv_e;
    BineGpuGplStats gpl_st;
    BineGpuSchedulerCoreConfig sched_cfg;
    BineGpuRenderingDesc rend_desc;
    BineGpuQueueSubmitDesc qsub_desc;
    BineGpuRenderApi api;

    /* Frozen frontend ABI invariant (`BineCoreApi == 232` bytes). */
    BINE_STATIC_ASSERT(sizeof(BineCoreApi) == 232u, "Frozen BineCoreApi size changed!");
    BINE_STATIC_ASSERT(sizeof(BineGameVkDirectOps) == 472u,
                       "Frozen BineGameVkDirectOps size changed!");
    BINE_STATIC_ASSERT(sizeof(BineGuestMemoryOps) == 264u,
                       "Frozen BineGuestMemoryOps size changed!");
    BINE_STATIC_ASSERT(sizeof(BineGameHints) == 232u, "Frozen BineGameHints size changed!");
    BINE_STATIC_ASSERT(sizeof(BineCoherenceOps) == 128u, "Frozen BineCoherenceOps size changed!");

    /* Compile-time signature check without ODR-referencing `bine_gpu_render_get_api`. */
    BINE_STATIC_ASSERT(
        sizeof(((BineGpuRenderGetApiFn)0 == &bine_gpu_render_get_api) ? 1 : 0) == sizeof(int),
        "bine_gpu_render_get_api signature mismatch");

    bine_gpu_submit_coalescer_config_init(&coal_cfg);
    bine_gpu_boundary_inputs_init(&bnd_in);
    bine_gpu_flush_decision_init(&flush_dec);
    if (coal_cfg.struct_size != 40u || coal_cfg.enabled != 1u || coal_cfg.max_units != 768u ||
        coal_cfg.idle_min_units != 192u || coal_cfg.small_submit_units != 32u ||
        coal_cfg.max_coalesce_us != 6000ull || bnd_in.struct_size != 64u ||
        flush_dec.struct_size != 24u) {
        fprintf(stderr, "SubmitCoalescer init mismatch\n");
        return 1;
    }

    bine_gpu_submit_sync_config_init(&sync_cfg);
    bine_gpu_semaphore_value_init(&sem_val);
    bine_gpu_low_latency_status_init(&ll_st);
    bine_gpu_latency_snapshot_init(&lat_snap);
    bine_gpu_direct_batch_meta_init(&batch_meta);
    bine_gpu_direct_submit_hooks_init(&ds_hooks);
    bine_gpu_direct_submit_stats_init(&ds_stats);
    if (sync_cfg.struct_size != 16u || sem_val.struct_size != 32u || ll_st.struct_size != 24u ||
        lat_snap.struct_size != 208u || batch_meta.struct_size != 40u ||
        ds_hooks.struct_size != 88u || ds_stats.struct_size != 80u) {
        fprintf(stderr, "SubmitSync / LowLatency / DirectSubmit init mismatch\n");
        return 1;
    }

    bine_gpu_secondary_pass_formats_init(&sec_fmt);
    bine_gpu_game_secondaries_counters_init(&sec_cnt);
    bine_gpu_breadcrumbs_view_lookup_init(&bc_lk);
    bine_gpu_breadcrumbs_config_init(&bc_cfg);
    bine_gpu_pass_trace_init(&pass_tr);
    bine_gpu_crumb_init(&crumb);
    bine_gpu_bindless_config_init(&bl_cfg);
    if (sec_fmt.struct_size != 96u || sec_fmt.rasterization_samples != 1u ||
        sec_cnt.struct_size != 40u || bc_lk.struct_size != 40u || bc_cfg.struct_size != 48u ||
        bc_cfg.enabled != 1u || pass_tr.struct_size != 888u || pass_tr.depth.samples != 1u ||
        crumb.struct_size != 192u || crumb.args_slot != 0xFFFFFFFFu ||
        bl_cfg.struct_size != 120u || bl_cfg.requested != 1u || bl_cfg.ready_tick_wanted != 1u) {
        fprintf(stderr, "GameSecondaries / Breadcrumbs / Bindless init mismatch\n");
        return 1;
    }

    bine_gpu_gpl_config_init(&gpl_cfg);
    bine_gpu_gpl_cache_key_init(&gpl_ck);
    bine_gpu_gpl_vertex_input_key_init(&vi_k);
    bine_gpu_gpl_pre_raster_key_init(&pr_k);
    bine_gpu_gpl_pre_raster_desc_init(&pr_d);
    bine_gpu_gpl_fragment_shader_key_init(&fs_k);
    bine_gpu_gpl_fragment_shader_desc_init(&fs_d);
    bine_gpu_gpl_fragment_output_key_init(&fo_k);
    bine_gpu_gpl_fragment_output_desc_init(&fo_d);
    bine_gpu_gpl_full_pipeline_key_init(&full_k);
    bine_gpu_gpl_pipeline_state_entry_init(&pstate_e);
    bine_gpu_gpl_spirv_entry_init(&spv_e);
    bine_gpu_gpl_stats_init(&gpl_st);
    if (gpl_cfg.struct_size != 48u || gpl_cfg.retain_lto != 1u || gpl_ck.struct_size != 40u ||
        vi_k.struct_size != 16u || vi_k.vertex_input_dynamic_state != 1u ||
        pr_k.struct_size != 64u || pr_k.depth_clip_enable != 1u || pr_d.struct_size != 56u ||
        fs_k.struct_size != 40u || fs_d.struct_size != 248u || fo_k.struct_size != 72u ||
        fo_d.struct_size != 312u || full_k.struct_size != 200u || pstate_e.struct_size != 776u ||
        spv_e.struct_size != 272u || gpl_st.struct_size != 128u) {
        fprintf(stderr, "GPL struct init mismatch\n");
        return 1;
    }

    bine_gpu_scheduler_core_config_init(&sched_cfg);
    bine_gpu_rendering_desc_init(&rend_desc);
    bine_gpu_queue_submit_desc_init(&qsub_desc);
    if (sched_cfg.struct_size != 40u || sched_cfg.pending_poll_limit_enabled != 1u ||
        rend_desc.struct_size != 480u || rend_desc.layer_count != 1u ||
        qsub_desc.struct_size != 320u || qsub_desc.waits[0].struct_size != 32u) {
        fprintf(stderr, "SchedulerCore struct init mismatch\n");
        return 1;
    }

    /* Usability check rejects NULL, short struct_size, and wrong abi_version. */
    if (bine_gpu_render_api_usable(NULL) != 0) {
        fprintf(stderr, "NULL api should not be usable\n");
        return 1;
    }
    bine_base_zero(&api, sizeof(api));
    api.struct_size = 8u;
    api.abi_version = BINE_GPU_RENDER_ABI_VERSION;
    if (bine_gpu_render_api_usable(&api) != 0) {
        fprintf(stderr, "Truncated api struct_size should not be usable\n");
        return 1;
    }
    api.struct_size = (uint32_t)sizeof(api);
    api.abi_version = BINE_GPU_RENDER_ABI_VERSION + 1u;
    if (bine_gpu_render_api_usable(&api) != 0) {
        fprintf(stderr, "Mismatched abi_version should not be usable\n");
        return 1;
    }
    api.abi_version = BINE_GPU_RENDER_ABI_VERSION;
    if (bine_gpu_render_api_usable(&api) != 1) {
        fprintf(stderr, "Valid api header should be usable\n");
        return 1;
    }

    {
        BineGpuGplConfig gcfg;
        BineGpuGplCacheKey ckey;
        BineGpuGplPreRasterKey prk;
        bine_gpu_gpl_config_init(&gcfg);
        gcfg.statics_ext_enabled = (uint32_t)BINE_GPU_GPL_CONFIG_STATICS_EXT;
        bine_gpu_gpl_config_set_eds3_pre_raster(&gcfg, 1);
        if (bine_gpu_gpl_config_eds3_pre_raster_enabled(&gcfg) != 1 ||
            (gcfg.statics_ext_enabled & (uint32_t)BINE_GPU_GPL_CONFIG_STATICS_EXT) == 0u) {
            return 1;
        }
        bine_gpu_gpl_config_set_eds3_pre_raster(&gcfg, 0);
        if (bine_gpu_gpl_config_eds3_pre_raster_enabled(&gcfg) != 0 ||
            bine_gpu_gpl_config_eds3_pre_raster_enabled(NULL) != 0) {
            return 1;
        }
        bine_gpu_gpl_cache_key_init(&ckey);
        ckey.header_flags = (uint32_t)BINE_GPU_GPL_CACHE_FLAG_DYNAMIC_TOPOLOGY |
                            (uint32_t)BINE_GPU_GPL_CACHE_FLAG_EDS3_PRE_RASTER;
        if (ckey.header_flags != 3u) {
            return 1;
        }
        bine_gpu_gpl_pre_raster_key_init(&prk);
        prk.vs_hash = 0x1122334455667788ULL;
        prk.gs_hash = 0x99AABBCCDDEEFF00ULL;
        prk.patch_control_points = 4u;
        prk.polygon_mode = 1u;
        prk.provoking_vertex = 1u;
        prk.negative_one_to_one = 1u;
        prk.depth_clip_enable = 0u;
        prk.depth_clamp_enable = 1u;
        bine_gpu_gpl_pre_raster_key_normalize_eds3(NULL);
        bine_gpu_gpl_pre_raster_key_normalize_eds3(&prk);
        if (prk.polygon_mode != 0u || prk.provoking_vertex != 0u ||
            prk.negative_one_to_one != 0u || prk.depth_clip_enable != 1u ||
            prk.depth_clamp_enable != 0u || prk.vs_hash != 0x1122334455667788ULL ||
            prk.gs_hash != 0x99AABBCCDDEEFF00ULL || prk.patch_control_points != 4u ||
            (BINE_VK_FEAT_DYNAMIC_POLYGON_MODE & BINE_VK_FEAT_DYNAMIC_PROVOKING_VERTEX) != 0ULL) {
            return 1;
        }
    }

#ifdef BINE_HAVE_VULKAN_HEADERS
    /* Verify handle compatibility with `<vulkan/vulkan.h>`. */
    {
        VkPipeline vk_pipe = VK_NULL_HANDLE;
        BineGpuVkPipeline abi_pipe = (BineGpuVkPipeline)vk_pipe;
        VkPipelineCache vk_cache = VK_NULL_HANDLE;
        BineGpuVkPipelineCache abi_cache = (BineGpuVkPipelineCache)vk_cache;
        (void)abi_pipe;
        (void)abi_cache;
    }
#endif

    return 0;
}

int main(void) {
    if (verify_gpu_render_abi_init_and_layouts() != 0) {
        return 1;
    }
    printf("bine_gpu_render_abi_test: PASS (sizeof(BineGpuRenderApi)=%lu)\n",
           (unsigned long)sizeof(BineGpuRenderApi));
    return 0;
}
