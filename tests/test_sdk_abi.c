/* SPDX-FileCopyrightText: Copyright 2026 bine contributors
 * SPDX-License-Identifier: 0BSD
 *
 * C99 ABI & joint-header inclusion test for all bine-sdk headers.
 */
#include <bine/base.h>
#include <bine/sdk.h>
#include <bine/mod_api.h>
#include <bine/dev_inspector.h>
#include <bine/dev_module.h>
#include <bine/frontend.h>
#include <bine/shader_frontend_abi.h>
#include <bine/frame_plugin.h>
#ifdef BINE_HAVE_VULKAN_HEADERS
#include <bine/frame_pipeline_sdk.h>
#include <bine/upscaler_backend_abi.h>
#endif

#include <stdio.h>
#include <string.h>

#if !defined(_WIN32)
#include <dlfcn.h>
#endif

static int check_abi_structs(void) {
    BineModApiInfo mod_info;
    BineDrawSemanticInfo draw_info;
    BineDevHostApi host_api;
    BineFramePluginCaps caps;
    BineFramePluginVkExtensions vk_exts;
    BineFrameHostInfo frame_host;
    BineUpscalerDispatchDesc upscaler_desc;
    BineRtDenoiserDispatchDesc denoiser_desc;
    BineFrameGenDispatchDesc fg_desc;
    BineLogSink log_sink;
    BineEnvOps env_ops;
    BineGuestMemoryOps guest_mem;
    BineGameHints game_hints;
    BineModHostOps mod_host;
    BineCommandSink cmd_sink;
    BineRuntimeServices rt_svc;
    BineHostSystemOps sys_ops;
    BineCoreApi core_api;
    BineFrontendImageDesc img_desc;
    BineFrontendModule frontend_mod;
    BineShaderRegisterModel reg_model;
    BineShaderResourceDesc res_desc;
    BineShaderStageDesc stage_desc;
    BineShaderArchiveScanCallbacks scan_cb;
    BineShaderFrontendVtable shader_vt;
    BineCfgFlowInst cfg_flow;
    BineShaderMemInfo shader_mem;
    BineShaderMotionPlan motion_plan;
    BineShaderUpscaleHints upscale_hints;
    BineShaderResourceBinding shader_res;
    BineShaderStageInterface stage_iface;
    BineSpirvModuleOps spv_mod_ops;
    BineSpirvBuilderOps spv_builder_ops;
    BineSpirvCustomEmitterVtable spv_custom_vt;
    BineSpirvEmitOptions spv_emit_opts;

    memset(&mod_info, 0, sizeof(mod_info));
    mod_info.struct_size = (uint32_t)sizeof(mod_info);
    mod_info.abi_version = BINE_MOD_API_INFO_ABI_VERSION;
    mod_info.api_version = BINE_MOD_API_VERSION;
    mod_info.api_min = BINE_MOD_API_MIN;
    if (mod_info.struct_size != 16u || mod_info.api_version < mod_info.api_min) {
        fprintf(stderr, "mod_info mismatch\n");
        return 1;
    }

    memset(&draw_info, 0, sizeof(draw_info));
    draw_info.struct_size = (uint32_t)sizeof(draw_info);
    draw_info.abi_version = BINE_DEV_INSPECTOR_ABI_VERSION;
    if (draw_info.struct_size != 48u || offsetof(BineDrawSemanticInfo, vs_hash) != 8u) {
        fprintf(stderr, "BineDrawSemanticInfo layout mismatch\n");
        return 1;
    }
    /* Check the signature at compile time without an ODR use: comparing the
     * function pointer with a pointer to the expected function type is a
     * constraint violation unless the types are compatible, and sizeof keeps
     * the whole expression unevaluated (no linker reference at -O0). */
    BINE_STATIC_ASSERT(
        sizeof(((uint32_t (*)(uint64_t, uint64_t, BineDrawSemanticInfo *))0 ==
                &BineQueryDrawSemantics)
                   ? 1
                   : 0) == sizeof(int),
        "BineQueryDrawSemantics signature mismatch");

    memset(&host_api, 0, sizeof(host_api));
    host_api.struct_size = (uint32_t)sizeof(host_api);
    host_api.abi_version = BINE_DEV_MODULE_ABI_VERSION;
    if (host_api.struct_size != 32u) {
        fprintf(stderr, "BineDevHostApi layout mismatch\n");
        return 1;
    }

    bine_frame_plugin_caps_vtable_init(&caps);
    bine_frame_plugin_vk_extensions_init(&vk_exts);
    bine_frame_host_info_init(&frame_host);
    bine_upscaler_dispatch_desc_init(&upscaler_desc);
    bine_rt_denoiser_dispatch_desc_init(&denoiser_desc);
    bine_frame_gen_dispatch_desc_init(&fg_desc);

    if (caps.struct_size != 40u || vk_exts.struct_size != 32u || frame_host.struct_size != 96u ||
        BINE_FRAME_PLUGIN_VTABLE_MIN_V1_SIZE != 72u || sizeof(BineFramePluginVtable) != 80u ||
        upscaler_desc.struct_size != 840u || upscaler_desc.inputs.struct_size != 664u ||
        denoiser_desc.struct_size != 600u || denoiser_desc.inputs.struct_size != 496u ||
        fg_desc.struct_size != 536u || fg_desc.inputs.struct_size != 448u) {
        fprintf(stderr, "frame_plugin struct sizes mismatch\n");
        return 1;
    }

    /* Role bit and dispatch flag alignment checks. */
    if (BINE_FRAME_ROLE_UPSCALER != 1u || BINE_FRAME_ROLE_FRAME_GEN != 2u ||
        BINE_FRAME_ROLE_RT_DENOISER != 4u || BINE_FRAME_ROLE_TAA != 8u) {
        fprintf(stderr, "role bit alignment mismatch\n");
        return 1;
    }
    if (BINE_FRAME_DISPATCH_IN_RENDER_PASS != (1u << 7)) {
        fprintf(stderr, "IN_RENDER_PASS flag bit mismatch\n");
        return 1;
    }

#ifdef BINE_HAVE_VULKAN_HEADERS
    if (BINE_FRAME_EVAL_EXECUTED != (BineFrameEvalStatus)BINE_UPSCALER_RESULT_EXECUTED ||
        BINE_FRAME_EVAL_FALLBACK_NATIVE != (BineFrameEvalStatus)BINE_UPSCALER_RESULT_FALLBACK ||
        BINE_FRAME_EVAL_ERROR != (BineFrameEvalStatus)BINE_UPSCALER_RESULT_ERROR) {
        fprintf(stderr, "eval status alignment mismatch\n");
        return 1;
    }
    if (sizeof(bine_upscaler_host_v1_t) != 80u || sizeof(bine_upscaler_backend_v1_t) != 48u ||
        sizeof(bine_frame_host_v1_t) != 96u) {
        fprintf(stderr, "upscaler/frame_pipeline_sdk host struct sizes mismatch\n");
        return 1;
    }
    if ((uint32_t)BINE_FRAME_DISPATCH_IN_RENDER_PASS != (uint32_t)BINE_FRAME_FLAG_IN_RENDER_PASS) {
        fprintf(stderr, "IN_RENDER_PASS vs frame_pipeline_sdk mismatch\n");
        return 1;
    }
    {
        bine_upscaler_dispatch_t udispatch;
        bine_upscaler_dispatch_init(&udispatch);
        udispatch.frame_index = 0x12345678u;
        udispatch.frame_index_u64 = 0x0000000312345678ULL;
        if (bine_upscaler_dispatch_frame_index(&udispatch) != 0x0000000312345678ULL) {
            fprintf(stderr, "64-bit frame_index helper mismatch\n");
            return 1;
        }
        udispatch.struct_size = (uint32_t)offsetof(bine_upscaler_dispatch_t, frame_index_u64);
        if (bine_upscaler_dispatch_frame_index(&udispatch) != 0x12345678ULL) {
            fprintf(stderr, "v1 32-bit frame_index fallback mismatch\n");
            return 1;
        }
    }
#endif

    bine_log_sink_init(&log_sink);
    bine_env_ops_init(&env_ops);
    bine_guest_memory_ops_init(&guest_mem);
    bine_game_hints_init(&game_hints);
    bine_mod_host_ops_init(&mod_host);
    bine_command_sink_init(&cmd_sink);
    bine_runtime_services_init(&rt_svc);
    bine_host_system_ops_init(&sys_ops);
    bine_host_system_ops_init(&sys_ops);
    bine_core_api_init(&core_api);
    core_api.system_ops = &sys_ops;
    bine_frontend_image_desc_init(&img_desc);
    bine_frontend_module_init(&frontend_mod);
    bine_shader_register_model_init(&reg_model);
    bine_shader_resource_desc_init(&res_desc);
    bine_shader_stage_desc_init(&stage_desc);
    bine_shader_archive_scan_callbacks_init(&scan_cb);
    bine_shader_frontend_vtable_init(&shader_vt);

    if (BINE_SET_UPSCALER_EXTENDED_CAP == 0u) {
        fprintf(stderr, "BINE_SET_UPSCALER_EXTENDED_CAP mismatch\n");
        return 1;
    }
    if (log_sink.struct_size != 32u || env_ops.struct_size != 72u ||
        guest_mem.struct_size != 264u || game_hints.struct_size != 232u ||
        mod_host.struct_size != 192u || cmd_sink.struct_size != 64u ||
        rt_svc.struct_size != 200u || sys_ops.struct_size != 136u || core_api.struct_size != 232u ||
        img_desc.struct_size != 48u || frontend_mod.struct_size != 120u ||
        reg_model.struct_size != 216u || res_desc.struct_size != 56u ||
        stage_desc.struct_size != 272u || scan_cb.struct_size != 32u ||
        shader_vt.struct_size != 56u || sizeof(cfg_flow) != 112u ||
        sizeof(shader_mem) != 60u || sizeof(motion_plan) != 48u ||
        sizeof(upscale_hints) != 40u || sizeof(shader_res) != 80u ||
        (sizeof(stage_iface) % 8u) != 0u || sizeof(spv_mod_ops) != 160u ||
        sizeof(spv_builder_ops) != 752u || sizeof(spv_custom_vt) != 288u ||
        sizeof(spv_emit_opts) != 88u) {
        fprintf(stderr, "frontend/shader ABI struct sizes mismatch\n");
        return 1;
    }

    return 0;
}

#if !defined(_WIN32)
static int check_example_plugin(const char *plugin_path) {
    void *lib = dlopen(plugin_path, RTLD_NOW | RTLD_LOCAL);
    union {
        void *obj;
        BineFramePluginGetVtableFn fn;
    } sym;
    const BineFramePluginVtable *vt;
    BineFramePluginCaps caps;
    BineUpscalerDispatchDesc desc;

    if (lib == NULL) {
        fprintf(stderr, "dlopen(%s) failed: %s\n", plugin_path, dlerror());
        return 1;
    }
    sym.obj = dlsym(lib, BINE_FRAME_PLUGIN_ENTRY_POINT);
    if (sym.fn == NULL) {
        fprintf(stderr, "dlsym(%s) missing\n", BINE_FRAME_PLUGIN_ENTRY_POINT);
        dlclose(lib);
        return 1;
    }
    vt = sym.fn();
    if (vt == NULL || vt->abi_version != BINE_FRAME_PLUGIN_ABI_VERSION ||
        vt->struct_size < BINE_FRAME_PLUGIN_VTABLE_MIN_V1_SIZE || vt->query_caps == NULL ||
        vt->dispatch_upscaler == NULL) {
        fprintf(stderr, "invalid vtable in %s\n", plugin_path);
        dlclose(lib);
        return 1;
    }
    bine_frame_plugin_caps_vtable_init(&caps);
    if (vt->query_caps(&caps) != 0 || (caps.roles & BINE_FRAME_ROLE_UPSCALER) == 0u) {
        fprintf(stderr, "query_caps failed in %s\n", plugin_path);
        dlclose(lib);
        return 1;
    }
    /* Dispatch with null command buffer should safely return ERROR without crashing. */
    bine_upscaler_dispatch_desc_init(&desc);
    if (vt->dispatch_upscaler(NULL, &desc) != BINE_FRAME_EVAL_ERROR) {
        fprintf(stderr, "unexpected dispatch result on null state\n");
        dlclose(lib);
        return 1;
    }
    dlclose(lib);
    return 0;
}

static int g_null_registered_mem = 0;
static int g_null_registered_hints = 0;

static int test_register_guest_memory(const BineGuestMemoryOps *ops) {
    if (ops != NULL && ops->struct_size >= sizeof(BineGuestMemoryOps) &&
        ops->tsc_frequency != NULL && ops->tsc_frequency() == 1000000000ULL) {
        g_null_registered_mem = 1;
        return 0;
    }
    return -1;
}

static int test_set_game_hints(const BineGameHints *hints) {
    if (hints != NULL && hints->struct_size >= sizeof(BineGameHints) &&
        (hints->flags & BINE_HINT_ACTIVE) != 0ull) {
        g_null_registered_hints = 1;
        return 0;
    }
    return -1;
}

static int check_example_frontend(const char *frontend_path) {
    void *lib = dlopen(frontend_path, RTLD_NOW | RTLD_LOCAL);
    union {
        void *obj;
        BineFrontendGetModuleFn fn;
    } sym;
    const BineFrontendModule *mod;
    BineHostSystemOps sys_ops;
    BineCoreApi core_api;
    BineFrontendImageDesc img;

    if (lib == NULL) {
        fprintf(stderr, "dlopen(%s) failed: %s\n", frontend_path, dlerror());
        return 1;
    }
    sym.obj = dlsym(lib, BINE_FRONTEND_ENTRY_SYMBOL);
    if (sym.fn == NULL) {
        fprintf(stderr, "dlsym(%s) missing\n", BINE_FRONTEND_ENTRY_SYMBOL);
        dlclose(lib);
        return 1;
    }
    mod = sym.fn(BINE_FRONTEND_ABI_VERSION);
    if (mod == NULL || mod->abi_version != BINE_FRONTEND_ABI_VERSION ||
        mod->struct_size < sizeof(BineFrontendModule) || mod->init == NULL ||
        mod->shutdown == NULL || mod->load_image == NULL || mod->run == NULL) {
        fprintf(stderr, "invalid BineFrontendModule in %s\n", frontend_path);
        dlclose(lib);
        return 1;
    }
    g_null_registered_mem = 0;
    g_null_registered_hints = 0;
    bine_host_system_ops_init(&sys_ops);
    bine_core_api_init(&core_api);
    core_api.system_ops = &sys_ops;
    core_api.register_guest_memory = test_register_guest_memory;
    core_api.set_game_hints = test_set_game_hints;
    if (mod->init(&core_api) != 0 || !g_null_registered_mem || !g_null_registered_hints) {
        fprintf(stderr, "frontend_null init/registration failed\n");
        dlclose(lib);
        return 1;
    }
    bine_frontend_image_desc_init(&img);
    img.title_id = "NULL0001";
    if (mod->load_image(&img) != 0 || mod->run(0, NULL) != 0) {
        fprintf(stderr, "frontend_null load_image/run failed\n");
        mod->shutdown();
        dlclose(lib);
        return 1;
    }
    mod->shutdown();
    dlclose(lib);
    return 0;
}

static int check_example_shader_frontend(const char *shader_frontend_path) {
    void *lib = dlopen(shader_frontend_path, RTLD_NOW | RTLD_LOCAL);
    union {
        void *obj;
        BineShaderFrontendGetVtableFn fn;
    } sym;
    const BineShaderFrontendVtable *vt;
    BineShaderRegisterModel reg_model;
    BineShaderStageDesc stage_desc;
    const uint8_t synth_code[16] = {
        0x00u, 0x00u, 0x01u, 0x01u, /* FSIN r1, r0 */
        0x00u, 0x01u, 0x02u, 0x02u, /* FCOS r2, r1 */
        0x00u, 0x02u, 0x03u, 0x03u, /* ATOMIC_ADD r3, r2, slot0 */
        0x00u, 0x00u, 0x00u, 0x04u  /* END */
    };

    if (lib == NULL) {
        fprintf(stderr, "dlopen(%s) failed: %s\n", shader_frontend_path, dlerror());
        return 1;
    }
    sym.obj = dlsym(lib, BINE_SHADER_FRONTEND_ENTRY_SYMBOL);
    if (sym.fn == NULL) {
        fprintf(stderr, "dlsym(%s) missing\n", BINE_SHADER_FRONTEND_ENTRY_SYMBOL);
        dlclose(lib);
        return 1;
    }
    vt = sym.fn();
    if (vt == NULL || vt->abi_version != BINE_SHADER_FRONTEND_ABI_VERSION ||
        vt->struct_size < sizeof(BineShaderFrontendVtable) || vt->frontend_name == NULL ||
        vt->get_register_model == NULL || vt->describe_stage == NULL ||
        vt->translate_to_ir == NULL) {
        fprintf(stderr, "invalid BineShaderFrontendVtable in %s\n", shader_frontend_path);
        dlclose(lib);
        return 1;
    }
    bine_shader_register_model_init(&reg_model);
    if (vt->get_register_model(32u, &reg_model) == 0 || reg_model.native_wave_size != 32u ||
        reg_model.exec_var != BINE_SHADER_FRONTEND_INVALID_VAR || reg_model.bank_count != 2u ||
        reg_model.total_vars != 48u) {
        fprintf(stderr, "shader_frontend_minimal get_register_model failed\n");
        dlclose(lib);
        return 1;
    }
    bine_shader_stage_desc_init(&stage_desc);
    if (vt->describe_stage(synth_code, (uint64_t)sizeof(synth_code),
                           (uint32_t)BINE_SHADER_STAGE_COMPUTE, &stage_desc) == 0 ||
        stage_desc.stage != (uint32_t)BINE_SHADER_STAGE_COMPUTE || stage_desc.wave_size != 32u ||
        stage_desc.program_hash == 0u ||
        stage_desc.register_model.exec_var != BINE_SHADER_FRONTEND_INVALID_VAR) {
        fprintf(stderr, "shader_frontend_minimal describe_stage failed\n");
        dlclose(lib);
        return 1;
    }
    dlclose(lib);
    return 0;
}
#endif

int main(int argc, char **argv) {
    if (check_abi_structs() != 0) {
        return 1;
    }
#if !defined(_WIN32)
    if (argc > 1 && argv[1][0] != '\0' && check_example_plugin(argv[1]) != 0) {
        return 1;
    }
    if (argc > 2 && argv[2][0] != '\0' && check_example_frontend(argv[2]) != 0) {
        return 1;
    }
    if (argc > 3 && argv[3][0] != '\0' && check_example_shader_frontend(argv[3]) != 0) {
        return 1;
    }
#else
    (void)argc;
    (void)argv;
#endif
    printf("bine_sdk_abi_test (C99): OK\n");
    return 0;
}
