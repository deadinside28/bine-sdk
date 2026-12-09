/* SPDX-FileCopyrightText: Copyright 2026 bine contributors
 * SPDX-License-Identifier: 0BSD
 *
 * Standalone C99 ABI layout, versioning, and joint-header compatibility test for
 * `include/bine/gpu_vulkan_abi.h`.
 */
#include <bine/sdk.h>
#include <bine/gpu_vulkan_abi.h>
#include <bine/frame_plugin.h>
#ifdef BINE_HAVE_VULKAN_HEADERS
#include <vulkan/vulkan.h>
#include <bine/frame_pipeline_sdk.h>
#include <bine/upscaler_backend_abi.h>
#endif

#include <stdio.h>

static int verify_gpu_vulkan_abi_init_and_layouts(void) {
    BineVkWindowSurfaceDesc surface_desc;
    BineVkImageFormatQuery fmt_query;
    BineVkImageFormatResult fmt_res;
    BineVkInstanceConfig inst_cfg;
    BineVkExternalDeviceDesc ext_dev;
    BineVkDeviceCaps dev_caps;
    BineVkTimelineConfig tl_cfg;
    BineVkTimelineSharedState tl_state;
    BineVkStagingBufferOps stg_buf_ops;
    BineVkStagingTickOps stg_tick_ops;
    BineVkStagingPoolConfig stg_cfg;
    BineVkStagingSlice stg_slice;
    BineVkSwapchainConfig sc_cfg;
    BineVkSwapchainState sc_state;
    BineGpuVulkanApi vk_api;

    /* Compile-time signature check without ODR-referencing `bine_gpu_vulkan_get_api`. */
    BINE_STATIC_ASSERT(
        sizeof(((BineGpuVulkanGetApiFn)0 == &bine_gpu_vulkan_get_api) ? 1 : 0) == sizeof(int),
        "bine_gpu_vulkan_get_api signature mismatch");

    bine_vk_window_surface_desc_init(&surface_desc);
    if (surface_desc.struct_size != 32u ||
        surface_desc.abi_version != BINE_GPU_VULKAN_ABI_VERSION ||
        surface_desc.window_system_type != (uint32_t)BINE_VK_WINDOW_HEADLESS) {
        fprintf(stderr, "BineVkWindowSurfaceDesc init mismatch\n");
        return 1;
    }

    bine_vk_image_format_query_init(&fmt_query);
    bine_vk_image_format_result_init(&fmt_res);
    if (fmt_query.struct_size != 32u || fmt_res.struct_size != 48u) {
        fprintf(stderr, "BineVkImageFormatQuery/Result size mismatch\n");
        return 1;
    }

    bine_vk_instance_config_init(&inst_cfg);
    if (inst_cfg.struct_size != 272u || inst_cfg.abi_version != BINE_GPU_VULKAN_ABI_VERSION ||
        inst_cfg.device_index != -1 ||
        inst_cfg.target_api_version != BINE_VK_TARGET_API_VERSION_1_3 ||
        inst_cfg.validation_core != 1u ||
        inst_cfg.nv_limits_mode != (uint32_t)BINE_VK_NV_LIMITS_AUTO ||
        inst_cfg.robustness != (int32_t)BINE_VK_TRISTATE_AUTO) {
        fprintf(stderr, "BineVkInstanceConfig init mismatch\n");
        return 1;
    }

    bine_vk_external_device_desc_init(&ext_dev);
    if (ext_dev.struct_size != 80u || ext_dev.subgroup_size != 64u ||
        ext_dev.non_coherent_atom_size != 64u) {
        fprintf(stderr, "BineVkExternalDeviceDesc init mismatch\n");
        return 1;
    }

    bine_vk_device_caps_init(&dev_caps);
    if (dev_caps.struct_size != 512u || dev_caps.graphics_family != BINE_VK_NO_QUEUE_FAMILY ||
        dev_caps.readback_family != BINE_VK_NO_QUEUE_FAMILY) {
        fprintf(stderr, "BineVkDeviceCaps init mismatch\n");
        return 1;
    }

    bine_vk_timeline_config_init(&tl_cfg);
    bine_vk_timeline_shared_state_init(&tl_state);
    if (tl_cfg.struct_size != 56u || tl_cfg.poll_interval_us != -1 ||
        tl_state.struct_size != 64u || tl_state.current_tick != 1u || tl_state.gpu_tick != 0u) {
        fprintf(stderr, "BineVkTimeline init mismatch\n");
        return 1;
    }

    bine_vk_staging_buffer_ops_init(&stg_buf_ops);
    bine_vk_staging_tick_ops_init(&stg_tick_ops);
    bine_vk_staging_pool_config_init(&stg_cfg);
    bine_vk_staging_slice_init(&stg_slice);
    if (stg_buf_ops.struct_size != 48u || stg_tick_ops.struct_size != 32u ||
        stg_cfg.struct_size != 56u || stg_cfg.vram_idle_ttl_ms != -1 ||
        stg_slice.struct_size != 56u) {
        fprintf(stderr, "BineVkStagingPool init mismatch\n");
        return 1;
    }

    bine_vk_swapchain_config_init(&sc_cfg);
    bine_vk_swapchain_state_init(&sc_state);
    if (sc_cfg.struct_size != 136u ||
        sc_cfg.requested_present_mode != (uint32_t)BINE_VK_PRESENT_MODE_AUTO ||
        sc_state.struct_size != 104u) {
        fprintf(stderr, "BineVkSwapchain init mismatch\n");
        return 1;
    }

    bine_gpu_vulkan_api_init(&vk_api);
    if (vk_api.struct_size != 520u || bine_gpu_vulkan_api_usable(&vk_api) != 0) {
        fprintf(stderr, "BineGpuVulkanApi usability guard mismatch\n");
        return 1;
    }

#ifdef BINE_HAVE_VULKAN_HEADERS
    /* Verify zero-cast type identity with native `<vulkan/vulkan.h>` handles & PFNs. */
    {
        VkInstance native_inst = VK_NULL_HANDLE;
        VkDevice native_dev = VK_NULL_HANDLE;
        VkSemaphore native_sem = VK_NULL_HANDLE;
        PFN_vkGetInstanceProcAddr native_gipa = NULL;
        dev_caps.instance = native_inst;
        dev_caps.device = native_dev;
        dev_caps.get_instance_proc_addr = native_gipa;
        tl_state.semaphore = native_sem;
        if (dev_caps.instance != native_inst || tl_state.semaphore != native_sem) {
            fprintf(stderr, "Vulkan handle assignment mismatch\n");
            return 1;
        }
    }
#endif

    return 0;
}

int main(void) {
    if (verify_gpu_vulkan_abi_init_and_layouts() != 0) {
        return 1;
    }
    printf("bine_gpu_vulkan_abi_test (C99): OK\n");
    return 0;
}
