/* SPDX-FileCopyrightText: Copyright 2026 bine contributors
 * SPDX-License-Identifier: 0BSD
 *
 * Minimal C99 frontend / dev-module skeleton using ONLY public bine-sdk headers.
 */
#include <bine/sdk.h>

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

BINE_DECLARE_MODULE(minimalFrontend, 1)

static BINE_SYSV int64_t minimal_init(uint64_t flags, void *out_ready) {
    (void)flags;
    if (out_ready) {
        *(uint32_t *)out_ready = 1u;
    }
    return 0;
}

BINE_EXPORT_SYSV(minimalFrontend, sceMinimalInit, minimal_init)
BINE_STUB_LOG(minimalFrontend, sceMinimalTerm, 0)

#ifdef BINE_SDK_STANDALONE
/* Standalone host harness stubs so the example links and runs without bb-probe. */
static int g_registered_modules = 0;
static int g_registered_exports = 0;

void bine_dev_register_module(const char *name, uint32_t version) {
    ++g_registered_modules;
    printf("[host-stub] register module: %s (v%u)\n", name, version);
}

void bine_dev_register_export(const char *module, const char *symbol, void *function) {
    ++g_registered_exports;
    printf("[host-stub] register export: %s::%s -> %p\n", module, symbol, function);
}

void bine_dev_log_stub(const char *module, const char *symbol) {
    printf("[host-stub] stub called: %s::%s\n", module, symbol);
}

uint32_t BineQueryDrawSemantics(uint64_t vs_hash, uint64_t ps_hash, BineDrawSemanticInfo *out) {
    if (!out) {
        return 0u;
    }
    memset(out, 0, sizeof(*out));
    out->struct_size = (uint32_t)sizeof(*out);
    out->abi_version = BINE_DEV_INSPECTOR_ABI_VERSION;
    out->vs_hash = vs_hash;
    out->ps_hash = ps_hash;
    out->vs_role = BINE_VS_ROLE_SCENE3D;
    out->ps_role = BINE_PS_ROLE_OPAQUE;
    out->camera_layout = BINE_CAMERA_VIEW_PROJECTION4X4;
    out->has_bone_palette = 1u;
    out->num_descriptors = 4;
    out->surface_uv_sampler_mask = 0x1u;
    return 1u;
}

size_t BineFormatDrawBadges(const BineDrawSemanticInfo *info, char *out, size_t cap) {
    const char *text = "[Scene3D] [Camera: VP4x4] [Skinned]";
    size_t len = strlen(text);
    if (out && cap > 0) {
        size_t copy = len < cap - 1 ? len : cap - 1;
        memcpy(out, text, copy);
        out[copy] = '\0';
    }
    (void)info;
    return len;
}

void BineInjectSetParam(uint32_t index, float x, float y, float z, float w) {
    printf("[host-stub] inject param[%u] = (%.2f, %.2f, %.2f, %.2f)\n", index, x, y, z, w);
}

void BineInjectClearParams(void) {
    printf("[host-stub] inject params cleared\n");
}

int main(void) {
    uint32_t ready = 0;
    int64_t rc = minimal_init(0, &ready);

    BineDrawSemanticInfo info;
    char badges[128] = {0};
    uint32_t ok = BineQueryDrawSemantics(0x1122334455667788ULL, 0x8877665544332211ULL, &info);
    if (ok) {
        BineFormatDrawBadges(&info, badges, sizeof(badges));
    }

    BineInjectSetParam(0, 1.0f, 2.0f, 3.0f, 4.0f);
    BineInjectClearParams();

    printf("bine-sdk minimal frontend OK: mod_api=%d..%d, modules=%d, exports=%d, init_rc=%" PRId64 ", ready=%u, badges=%s\n",
           BINE_MOD_API_MIN, BINE_MOD_API_VERSION,
           g_registered_modules, g_registered_exports,
           rc, ready, ok ? badges : "unknown");
    return (rc == 0 && ready == 1u && ok) ? 0 : 1;
}
#endif
