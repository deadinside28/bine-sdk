/* SPDX-FileCopyrightText: Copyright 2026 bine contributors
 * SPDX-License-Identifier: 0BSD
 *
 * Minimal C99 upscaler frame plugin example implementing the unified ABI in
 * <bine/frame_plugin.h> (`BineFramePluginGetVtable`).
 *
 * Demonstrates standalone compilation in pure C99 without C++ or internal bine
 * headers: checks host/dispatch ABI versions, resolves `vkCmdBlitImage` via
 * `host->get_device_proc_addr`, and executes a linear blit passthrough from
 * `inputs.colour` to `output_colour` (or falls back natively if inside a render
 * pass or if formats/extents are unsuitable).
 */
#define BINE_FRAME_PLUGIN_IMPLEMENTATION 1
#define BINE_FRAME_PLUGIN_INCLUDE_VULKAN 1
#include <bine/frame_plugin.h>

#include <stdlib.h>
#include <string.h>

typedef struct PassthroughState {
    BineFrameHostInfo host;
    PFN_vkCmdBlitImage cmd_blit;
    PFN_vkCmdPipelineBarrier cmd_barrier;
    PFN_vkGetPhysicalDeviceFormatProperties get_format_props;
} PassthroughState;

static int is_depth_or_integer_format(VkFormat fmt) {
    switch (fmt) {
    case VK_FORMAT_UNDEFINED:
    case VK_FORMAT_D16_UNORM:
    case VK_FORMAT_X8_D24_UNORM_PACK32:
    case VK_FORMAT_D32_SFLOAT:
    case VK_FORMAT_S8_UINT:
    case VK_FORMAT_D16_UNORM_S8_UINT:
    case VK_FORMAT_D24_UNORM_S8_UINT:
    case VK_FORMAT_D32_SFLOAT_S8_UINT:
    case VK_FORMAT_R8_UINT:
    case VK_FORMAT_R8_SINT:
    case VK_FORMAT_R8G8_UINT:
    case VK_FORMAT_R8G8_SINT:
    case VK_FORMAT_R8G8B8_UINT:
    case VK_FORMAT_R8G8B8_SINT:
    case VK_FORMAT_B8G8R8_UINT:
    case VK_FORMAT_B8G8R8_SINT:
    case VK_FORMAT_R8G8B8A8_UINT:
    case VK_FORMAT_R8G8B8A8_SINT:
    case VK_FORMAT_B8G8R8A8_UINT:
    case VK_FORMAT_B8G8R8A8_SINT:
    case VK_FORMAT_A8B8G8R8_UINT_PACK32:
    case VK_FORMAT_A8B8G8R8_SINT_PACK32:
    case VK_FORMAT_A2R10G10B10_UINT_PACK32:
    case VK_FORMAT_A2R10G10B10_SINT_PACK32:
    case VK_FORMAT_A2B10G10R10_UINT_PACK32:
    case VK_FORMAT_A2B10G10R10_SINT_PACK32:
    case VK_FORMAT_R16_UINT:
    case VK_FORMAT_R16_SINT:
    case VK_FORMAT_R16G16_UINT:
    case VK_FORMAT_R16G16_SINT:
    case VK_FORMAT_R16G16B16_UINT:
    case VK_FORMAT_R16G16B16_SINT:
    case VK_FORMAT_R16G16B16A16_UINT:
    case VK_FORMAT_R16G16B16A16_SINT:
    case VK_FORMAT_R32_UINT:
    case VK_FORMAT_R32_SINT:
    case VK_FORMAT_R32G32_UINT:
    case VK_FORMAT_R32G32_SINT:
    case VK_FORMAT_R32G32B32_UINT:
    case VK_FORMAT_R32G32B32_SINT:
    case VK_FORMAT_R32G32B32A32_UINT:
    case VK_FORMAT_R32G32B32A32_SINT:
    case VK_FORMAT_R64_UINT:
    case VK_FORMAT_R64_SINT:
    case VK_FORMAT_R64G64_UINT:
    case VK_FORMAT_R64G64_SINT:
    case VK_FORMAT_R64G64B64_UINT:
    case VK_FORMAT_R64G64B64_SINT:
    case VK_FORMAT_R64G64B64A64_UINT:
    case VK_FORMAT_R64G64B64A64_SINT:
        return 1;
    default:
        return 0;
    }
}

static int32_t passthrough_query_caps(BineFramePluginCaps *out_caps) {
    if (out_caps == NULL || out_caps->struct_size < BINE_FRAME_PLUGIN_CAPS_MIN_V1_SIZE) {
        return (int32_t)VK_ERROR_INITIALIZATION_FAILED;
    }
    const uint32_t capacity = out_caps->struct_size;
    const uint32_t filled =
        capacity < (uint32_t)sizeof(*out_caps) ? capacity : (uint32_t)sizeof(*out_caps);
    bine_frame_zero(out_caps, filled);
    out_caps->struct_size = filled;
    out_caps->abi_version = BINE_FRAME_PLUGIN_ABI_VERSION;
    out_caps->roles = BINE_FRAME_ROLE_UPSCALER;
    out_caps->supported_tiers_mask = (1u << BINE_INPUT_TIER_NATIVE_UPSCALER) |
                                     (1u << BINE_INPUT_TIER_TAA_REPLACE) |
                                     (1u << BINE_INPUT_TIER_PARTIAL_SYNTH) |
                                     (1u << BINE_INPUT_TIER_SYNTHESIZED_DRS);
    out_caps->required_channels = bine_frame_channel_bit(BINE_FRAME_CHANNEL_COLOR_UNRESOLVED) |
                                  bine_frame_channel_bit(BINE_FRAME_CHANNEL_OUTPUT_COLOR);
    out_caps->desired_channels = bine_frame_channel_bit(BINE_FRAME_CHANNEL_DEPTH);
    out_caps->accept_estimated = 1u;
    return (int32_t)VK_SUCCESS;
}

static int32_t passthrough_init(const BineFrameHostInfo *host, void **out_user_ctx) {
    PassthroughState *state;
    size_t copy_size;
    if (host == NULL || out_user_ctx == NULL ||
        host->abi_version != BINE_FRAME_PLUGIN_ABI_VERSION ||
        host->struct_size < offsetof(BineFrameHostInfo, get_device_proc_addr) + 8u ||
        host->device == VK_NULL_HANDLE || host->get_device_proc_addr == NULL) {
        return (int32_t)VK_ERROR_INITIALIZATION_FAILED;
    }
    state = (PassthroughState *)calloc(1, sizeof(*state));
    if (state == NULL) {
        return (int32_t)VK_ERROR_OUT_OF_HOST_MEMORY;
    }
    copy_size = host->struct_size < sizeof(state->host) ? host->struct_size : sizeof(state->host);
    memcpy(&state->host, host, copy_size);
    state->cmd_blit =
        (PFN_vkCmdBlitImage)host->get_device_proc_addr(host->device, "vkCmdBlitImage");
    state->cmd_barrier =
        (PFN_vkCmdPipelineBarrier)host->get_device_proc_addr(host->device, "vkCmdPipelineBarrier");
    if (host->instance != VK_NULL_HANDLE && host->get_instance_proc_addr != NULL) {
        state->get_format_props = (PFN_vkGetPhysicalDeviceFormatProperties)
            host->get_instance_proc_addr(host->instance, "vkGetPhysicalDeviceFormatProperties");
    }
    if (state->cmd_blit == NULL || state->cmd_barrier == NULL) {
        free(state);
        return (int32_t)VK_ERROR_INITIALIZATION_FAILED;
    }
    if (state->host.log_fn != NULL) {
        state->host.log_fn(state->host.user_data, 0, "plugin_upscaler_passthrough: initialized");
    }
    *out_user_ctx = state;
    return (int32_t)VK_SUCCESS;
}

static void passthrough_shutdown(void *user_ctx) {
    free(user_ctx);
}

static BineFrameEvalStatus passthrough_dispatch_upscaler(
    void *user_ctx, const BineUpscalerDispatchDesc *desc) {
    PassthroughState *state = (PassthroughState *)user_ctx;
    VkImageBlit region;
    VkImageMemoryBarrier barriers[2];
    VkImageLayout src_before;
    VkImageLayout dst_before;
    VkFormat src_fmt;
    VkFormat dst_fmt;
    uint32_t dst_x = 0u;
    uint32_t dst_y = 0u;
    uint32_t dst_w;
    uint32_t dst_h;

    if (state == NULL || desc == NULL || desc->command_buffer == VK_NULL_HANDLE ||
        desc->abi_version != BINE_FRAME_PLUGIN_ABI_VERSION ||
        desc->struct_size < sizeof(BineUpscalerDispatchDesc) ||
        desc->inputs.abi_version != BINE_FRAME_PLUGIN_ABI_VERSION ||
        desc->inputs.struct_size < sizeof(BineUpscalerInputs)) {
        return BINE_FRAME_EVAL_ERROR;
    }
    if ((desc->inputs.flags & BINE_FRAME_DISPATCH_IN_RENDER_PASS) != 0u) {
        return BINE_FRAME_EVAL_FALLBACK_NATIVE;
    }
    if (!bine_frame_image_usable(&desc->inputs.colour) ||
        !bine_frame_image_usable(&desc->output_colour) ||
        desc->inputs.colour.width == 0u || desc->inputs.colour.height == 0u ||
        desc->output_colour.width == 0u || desc->output_colour.height == 0u ||
        (desc->inputs.colour.slot_flags & BINE_FRAME_IMAGE_DEPTH) != 0u ||
        (desc->output_colour.slot_flags & BINE_FRAME_IMAGE_DEPTH) != 0u) {
        return BINE_FRAME_EVAL_FALLBACK_NATIVE;
    }
    src_fmt = (VkFormat)desc->inputs.colour.format;
    dst_fmt = (VkFormat)desc->output_colour.format;
    if (is_depth_or_integer_format(src_fmt) || is_depth_or_integer_format(dst_fmt)) {
        return BINE_FRAME_EVAL_FALLBACK_NATIVE;
    }
    if (state->get_format_props != NULL && state->host.physical_device != VK_NULL_HANDLE) {
        VkFormatProperties src_props;
        VkFormatProperties dst_props;
        memset(&src_props, 0, sizeof(src_props));
        memset(&dst_props, 0, sizeof(dst_props));
        state->get_format_props(state->host.physical_device, src_fmt, &src_props);
        state->get_format_props(state->host.physical_device, dst_fmt, &dst_props);
        if ((src_props.optimalTilingFeatures & VK_FORMAT_FEATURE_BLIT_SRC_BIT) == 0u ||
            (src_props.optimalTilingFeatures &
             VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT) == 0u ||
            (dst_props.optimalTilingFeatures & VK_FORMAT_FEATURE_BLIT_DST_BIT) == 0u) {
            return BINE_FRAME_EVAL_FALLBACK_NATIVE;
        }
    }
    dst_w = desc->output_colour.width;
    dst_h = desc->output_colour.height;
    if ((desc->inputs.flags & BINE_FRAME_DISPATCH_OUTPUT_REGION) != 0u ||
        (desc->output_region_width > 0u && desc->output_region_height > 0u)) {
        if (desc->output_region_width == 0u || desc->output_region_height == 0u ||
            desc->output_region_x + desc->output_region_width > desc->output_colour.width ||
            desc->output_region_y + desc->output_region_height > desc->output_colour.height) {
            return BINE_FRAME_EVAL_FALLBACK_NATIVE;
        }
        dst_x = desc->output_region_x;
        dst_y = desc->output_region_y;
        dst_w = desc->output_region_width;
        dst_h = desc->output_region_height;
    }

    src_before = (VkImageLayout)desc->inputs.colour.layout_before;
    dst_before = (VkImageLayout)desc->output_colour.layout_before;

    memset(barriers, 0, sizeof(barriers));
    barriers[0].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barriers[0].srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
    barriers[0].dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    barriers[0].oldLayout = src_before;
    barriers[0].newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    barriers[0].srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barriers[0].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barriers[0].image = desc->inputs.colour.image;
    barriers[0].subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    barriers[0].subresourceRange.levelCount = 1u;
    barriers[0].subresourceRange.layerCount = 1u;

    barriers[1].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barriers[1].srcAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    barriers[1].dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barriers[1].oldLayout = dst_before;
    barriers[1].newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barriers[1].srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barriers[1].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barriers[1].image = desc->output_colour.image;
    barriers[1].subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    barriers[1].subresourceRange.levelCount = 1u;
    barriers[1].subresourceRange.layerCount = 1u;

    state->cmd_barrier(desc->command_buffer, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                       VK_PIPELINE_STAGE_TRANSFER_BIT, 0u, 0u, NULL, 0u, NULL, 2u, barriers);

    memset(&region, 0, sizeof(region));
    region.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    region.srcSubresource.layerCount = 1u;
    region.srcOffsets[1].x = (int32_t)desc->inputs.colour.width;
    region.srcOffsets[1].y = (int32_t)desc->inputs.colour.height;
    region.srcOffsets[1].z = 1;
    region.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    region.dstSubresource.layerCount = 1u;
    region.dstOffsets[0].x = (int32_t)dst_x;
    region.dstOffsets[0].y = (int32_t)dst_y;
    region.dstOffsets[0].z = 0;
    region.dstOffsets[1].x = (int32_t)(dst_x + dst_w);
    region.dstOffsets[1].y = (int32_t)(dst_y + dst_h);
    region.dstOffsets[1].z = 1;

    state->cmd_blit(desc->command_buffer, desc->inputs.colour.image,
                    VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, desc->output_colour.image,
                    VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1u, &region, VK_FILTER_LINEAR);

    barriers[0].srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    barriers[0].dstAccessMask = VK_ACCESS_MEMORY_READ_BIT;
    barriers[0].oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    barriers[0].newLayout =
        (VkImageLayout)desc->inputs.colour.layout_after != VK_IMAGE_LAYOUT_UNDEFINED
            ? (VkImageLayout)desc->inputs.colour.layout_after
            : VK_IMAGE_LAYOUT_GENERAL;

    barriers[1].srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barriers[1].dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    barriers[1].oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barriers[1].newLayout =
        (VkImageLayout)desc->output_colour.layout_after != VK_IMAGE_LAYOUT_UNDEFINED
            ? (VkImageLayout)desc->output_colour.layout_after
            : VK_IMAGE_LAYOUT_GENERAL;

    state->cmd_barrier(desc->command_buffer, VK_PIPELINE_STAGE_TRANSFER_BIT,
                       VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0u, 0u, NULL, 0u, NULL, 2u, barriers);

    return BINE_FRAME_EVAL_EXECUTED;
}

static const BineFramePluginVtable g_passthrough_vtable = {
    .struct_size = (uint32_t)sizeof(BineFramePluginVtable),
    .abi_version = BINE_FRAME_PLUGIN_ABI_VERSION,
    .name = "bine_upscaler_passthrough",
    .plugin_version = 1u,
    .reserved = 0u,
    .init = passthrough_init,
    .shutdown = passthrough_shutdown,
    .query_caps = passthrough_query_caps,
    .dispatch_upscaler = passthrough_dispatch_upscaler,
    .dispatch_denoiser = NULL,
    .dispatch_frame_gen = NULL,
    .query_required_vk_extensions = NULL
};

BINE_FRAME_PLUGIN_EXPORT const BineFramePluginVtable *BineFramePluginGetVtable(void) {
    return &g_passthrough_vtable;
}
