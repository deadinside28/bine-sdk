/* SPDX-FileCopyrightText: Copyright 2026 bine contributors
 * SPDX-License-Identifier: 0BSD
 *
 * Standalone C99 ABI layout, versioning, and joint-header compatibility test for
 * `include/bine/gpu_upscale_abi.h`.
 */
#include <bine/sdk.h>
#include <bine/gpu_upscale_abi.h>
#include <bine/frame_plugin.h>
#ifdef BINE_HAVE_VULKAN_HEADERS
#include <vulkan/vulkan.h>
#include <bine/frame_pipeline_sdk.h>
#include <bine/upscaler_backend_abi.h>
#endif

#include <stdio.h>

static int verify_gpu_upscale_abi_init_and_layouts(void) {
    BineUpscaleSyncOps sync_ops;
    BineUpscaleImageDesc img_desc;
    BineDlssFeatureDesc dlss_feat;
    BineDlssEvalDesc dlss_eval;
    BineDlssFrameGenDesc dlss_fg;
    BineDlssFrameGenEvalDesc dlss_fg_eval;
    BineFsr411Config fsr411_cfg;
    BineFsr411FrameDesc fsr411_frame;
    BineFsr4FrameDesc fsr4_frame;
    BineFgAmdFrameDesc fg_amd_frame;
    BineVbaoAoPassDesc vbao_ao;
    BineVbaoDebugViewDesc vbao_dbg;
    BineCameraPoseDesc cam_pose;
    BineCameraMotionRecordDesc cam_rec;
    BineCameraOverlayDesc cam_ovl;
    BineUpscaleStageHints hints;
    BineUpscaleDrawStateDesc draw_state;
    BineObjectMotionConfig obj_cfg;
    BineObjectMotionDrawDesc obj_draw;
    BineObjectMotionTargetOut obj_target;
    BineSceneNativeImageDesc scene_img;
    BineSceneViewDesc scene_view;
    BineSceneTargetOut scene_out;
    BineFrameGenSceneDesc fg_scene;
    BineFrameGenOutputDesc fg_out;
    BineUpscalerConfig up_cfg;
    BineUpscalerRuntimeParams up_params;
    BineUpscalerHdrRunDesc up_hdr;
    BineUpscalerScaledRunDesc up_scaled;
    BineUpscalerUiOnlyDesc up_ui;
    BineDumpImageDesc dump_img;
    BineImageDiffImageDesc diff_img;
    BineImageDiffMetrics diff_metrics;
    BineCapHeaderDesc cap_hdr;
    BineCapRecordDesc cap_rec;
    BineTraceHeaderDesc trace_hdr;
    BineTraceEnvDesc trace_env;
    BineTraceFrameDesc trace_frame;
    BineTraceRefImageDesc trace_img;
    BineTraceFileDesc trace_file;
    BineFsr4StatusOut fsr4_status;
    BineFrameGenStatusOut fg_status;
    BineUpscalerStatusOut up_status;
    BineGpuUpscaleApi up_api;

    /* Compile-time signature check without ODR-referencing `bine_gpu_upscale_get_api`. */
    BINE_STATIC_ASSERT(
        sizeof(((BineGpuUpscaleGetApiFn)0 == &bine_gpu_upscale_get_api) ? 1 : 0) == sizeof(int),
        "bine_gpu_upscale_get_api signature mismatch");

    bine_upscale_sync_ops_init(&sync_ops);
    bine_upscale_image_desc_init(&img_desc);
    if (sync_ops.struct_size != 160u || sync_ops.abi_version != BINE_GPU_UPSCALE_ABI_VERSION ||
        img_desc.struct_size != 48u || img_desc.abi_version != BINE_GPU_UPSCALE_ABI_VERSION) {
        fprintf(stderr, "BineUpscaleSyncOps/ImageDesc init mismatch\n");
        return 1;
    }

    bine_dlss_feature_desc_init(&dlss_feat);
    bine_dlss_eval_desc_init(&dlss_eval);
    bine_dlss_frame_gen_desc_init(&dlss_fg);
    bine_dlss_frame_gen_eval_desc_init(&dlss_fg_eval);
    if (dlss_feat.struct_size != 32u || dlss_eval.struct_size != 224u ||
        dlss_eval.color.struct_size != 48u || dlss_fg.struct_size != 32u ||
        dlss_fg_eval.struct_size != 528u || dlss_fg_eval.hudless.struct_size != 48u) {
        fprintf(stderr, "DLSS ABI struct init mismatch\n");
        return 1;
    }

    bine_fsr411_config_init(&fsr411_cfg);
    bine_fsr411_frame_desc_init(&fsr411_frame);
    bine_fsr4_frame_desc_init(&fsr4_frame);
    bine_fg_amd_frame_desc_init(&fg_amd_frame);
    if (fsr411_cfg.struct_size != 40u || fsr411_frame.struct_size != 248u ||
        fsr411_frame.ring_slot != 0xFFFFFFFFu || fsr4_frame.struct_size != 264u ||
        fg_amd_frame.struct_size != 344u) {
        fprintf(stderr, "FSR4 / AMD FG ABI struct init mismatch\n");
        return 1;
    }

    bine_vbao_ao_pass_desc_init(&vbao_ao);
    bine_vbao_debug_view_desc_init(&vbao_dbg);
    if (vbao_ao.struct_size != 256u || vbao_ao.blur_taps != 2 || vbao_dbg.struct_size != 120u) {
        fprintf(stderr, "VBAO ABI struct init mismatch\n");
        return 1;
    }

    bine_camera_pose_desc_init(&cam_pose);
    bine_camera_motion_record_desc_init(&cam_rec);
    bine_camera_overlay_desc_init(&cam_ovl);
    bine_upscale_stage_hints_init(&hints);
    bine_upscale_draw_state_desc_init(&draw_state);
    if (cam_pose.struct_size != 128u || cam_rec.struct_size != 48u || cam_ovl.struct_size != 48u ||
        hints.struct_size != 48u || draw_state.struct_size != 24u) {
        fprintf(stderr, "Camera / Hints ABI struct init mismatch\n");
        return 1;
    }

    bine_object_motion_config_init(&obj_cfg);
    bine_object_motion_draw_desc_init(&obj_draw);
    bine_object_motion_target_out_init(&obj_target);
    if (obj_cfg.struct_size != 40u || obj_cfg.frame_slots != 4u ||
        obj_draw.struct_size != 112u || obj_target.struct_size != 40u) {
        fprintf(stderr, "ObjectMotion ABI struct init mismatch\n");
        return 1;
    }

    bine_scene_native_image_desc_init(&scene_img);
    bine_scene_view_desc_init(&scene_view);
    bine_scene_target_out_init(&scene_out);
    if (scene_img.struct_size != 72u || scene_img.mip_levels != 1u ||
        scene_view.struct_size != 40u || scene_out.struct_size != 40u) {
        fprintf(stderr, "SceneTargets ABI struct init mismatch\n");
        return 1;
    }

    bine_frame_gen_scene_desc_init(&fg_scene);
    bine_frame_gen_output_desc_init(&fg_out);
    if (fg_scene.struct_size != 432u || fg_out.struct_size != 88u) {
        fprintf(stderr, "FrameGen ABI struct init mismatch\n");
        return 1;
    }

    bine_upscaler_config_init(&up_cfg);
    bine_upscaler_runtime_params_init(&up_params);
    bine_upscaler_hdr_run_desc_init(&up_hdr);
    bine_upscaler_scaled_run_desc_init(&up_scaled);
    bine_upscaler_ui_only_desc_init(&up_ui);
    if (up_cfg.struct_size != 40u || up_cfg.target_width != 1920u ||
        up_params.struct_size != 64u || up_hdr.struct_size != 192u ||
        up_scaled.struct_size != 208u || up_ui.struct_size != 128u) {
        fprintf(stderr, "Upscaler ABI struct init mismatch\n");
        return 1;
    }

    bine_dump_image_desc_init(&dump_img);
    bine_image_diff_image_desc_init(&diff_img);
    bine_image_diff_metrics_init(&diff_metrics);
    bine_cap_header_desc_init(&cap_hdr);
    bine_cap_record_desc_init(&cap_rec);
    bine_trace_header_desc_init(&trace_hdr);
    bine_trace_env_desc_init(&trace_env);
    bine_trace_frame_desc_init(&trace_frame);
    bine_trace_ref_image_desc_init(&trace_img);
    bine_trace_file_desc_init(&trace_file);
    if (dump_img.struct_size != 48u || diff_img.struct_size != 32u ||
        diff_metrics.struct_size != 64u || cap_hdr.struct_size != 32u ||
        cap_rec.struct_size != 112u || cap_rec.subgroup_size != 64u ||
        trace_hdr.struct_size != 32u || trace_env.struct_size != 56u ||
        trace_frame.struct_size != 88u || trace_img.struct_size != 56u ||
        trace_file.struct_size != 48u) {
        fprintf(stderr, "Capture / ImageDiff / BineCap / BineTrace ABI struct init mismatch\n");
        return 1;
    }

    bine_fsr4_status_out_init(&fsr4_status);
    bine_frame_gen_status_out_init(&fg_status);
    bine_upscaler_status_out_init(&up_status);
    if (fsr4_status.struct_size != 48u || fg_status.struct_size != 56u ||
        up_status.struct_size != 64u) {
        fprintf(stderr, "Status ABI struct init mismatch\n");
        return 1;
    }

    bine_gpu_upscale_api_init(&up_api);
    if (up_api.struct_size != 1512u || bine_gpu_upscale_api_usable(&up_api) != 0) {
        fprintf(stderr, "BineGpuUpscaleApi usability guard mismatch\n");
        return 1;
    }

#ifdef BINE_HAVE_VULKAN_HEADERS
    /* Verify zero-cast type identity with native `<vulkan/vulkan.h>` handles. */
    {
        VkImage native_image = VK_NULL_HANDLE;
        VkImageView native_view = VK_NULL_HANDLE;
        VkCommandBuffer native_cmd = VK_NULL_HANDLE;
        VkSampler native_sampler = VK_NULL_HANDLE;
        img_desc.image = native_image;
        img_desc.view = native_view;
        fsr411_frame.cmdbuf = native_cmd;
        fg_out.lut_sampler = native_sampler;
        if (img_desc.image != native_image || img_desc.view != native_view ||
            fsr411_frame.cmdbuf != native_cmd || fg_out.lut_sampler != native_sampler) {
            fprintf(stderr, "Vulkan handle assignment mismatch\n");
            return 1;
        }
    }
#endif

    return 0;
}

int main(void) {
    if (verify_gpu_upscale_abi_init_and_layouts() != 0) {
        return 1;
    }
    printf("bine_gpu_upscale_abi_test (C99): OK\n");
    return 0;
}
