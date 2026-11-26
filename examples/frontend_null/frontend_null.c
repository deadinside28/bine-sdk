/* SPDX-FileCopyrightText: Copyright 2026 bine contributors
 * SPDX-License-Identifier: 0BSD
 *
 * Minimal C99 platform/CPU frontend example implementing `BineFrontendGetModule`.
 * Demonstrates how an external frontend connects to `bine` using only `include/bine/frontend.h`.
 */
#include <bine/frontend.h>
#include <stddef.h>
#include <stdint.h>

static const BineCoreApi *g_core = NULL;
static BineGuestMemoryOps g_mem_ops;
static BineGameHints g_game_hints;
static BineFrontendModule g_module;
static uint64_t g_generation = 0u;
static void *g_fault_recover = NULL;
static int g_initialized = 0;

static int null_is_mapped(uint64_t address, uint64_t size) {
    (void)address;
    (void)size;
    return 0;
}

static int null_vma_info(uint64_t address, int32_t *out_prot, int32_t *out_type, uint64_t *out_end) {
    (void)address;
    if (out_prot != NULL) {
        *out_prot = 0;
    }
    if (out_type != NULL) {
        *out_type = 0;
    }
    if (out_end != NULL) {
        *out_end = 0u;
    }
    return 0;
}

static int null_region_info(uint64_t address, uint64_t *out_start, uint64_t *out_end,
                            int32_t *out_mapped) {
    (void)address;
    if (out_start != NULL) {
        *out_start = 0u;
    }
    if (out_end != NULL) {
        *out_end = 0u;
    }
    if (out_mapped != NULL) {
        *out_mapped = 0;
    }
    return 0;
}

static int null_direct_phys(uint64_t address, uint64_t *out_phys, uint64_t *out_end) {
    (void)address;
    if (out_phys != NULL) {
        *out_phys = 0u;
    }
    if (out_end != NULL) {
        *out_end = 0u;
    }
    return 0;
}

static const uint64_t *null_memory_generation(void) {
    return &g_generation;
}

static int null_pool_fd(void) {
    return -1;
}

static void **null_fault_recover_slot(void) {
    return &g_fault_recover;
}

static uint64_t null_tsc_frequency(void) {
    return 1000000000ULL;
}

static int null_read_guest(uint64_t address, void *out_data, uint64_t size) {
    (void)address;
    (void)out_data;
    (void)size;
    return 0;
}

static int null_write_guest(uint64_t address, const void *data, uint64_t size) {
    (void)address;
    (void)data;
    (void)size;
    return 0;
}

static void init_tables(void) {
    if (g_mem_ops.struct_size == 0u) {
        bine_guest_memory_ops_init(&g_mem_ops);
        g_mem_ops.is_mapped = null_is_mapped;
        g_mem_ops.vma_info = null_vma_info;
        g_mem_ops.region_info = null_region_info;
        g_mem_ops.direct_phys = null_direct_phys;
        g_mem_ops.memory_generation = null_memory_generation;
        g_mem_ops.pool_fd = null_pool_fd;
        g_mem_ops.fault_recover_slot = null_fault_recover_slot;
        g_mem_ops.tsc_frequency = null_tsc_frequency;
        g_mem_ops.read_guest = null_read_guest;
        g_mem_ops.write_guest = null_write_guest;
    }
    if (g_game_hints.struct_size == 0u) {
        bine_game_hints_init(&g_game_hints);
        g_game_hints.title_id[0] = 'N';
        g_game_hints.title_id[1] = 'U';
        g_game_hints.title_id[2] = 'L';
        g_game_hints.title_id[3] = 'L';
        g_game_hints.title_id[4] = '0';
        g_game_hints.title_id[5] = '0';
        g_game_hints.title_id[6] = '0';
        g_game_hints.title_id[7] = '1';
        g_game_hints.flags = BINE_HINT_ACTIVE | BINE_HINT_INDIRECT_DRAW_GUARD;
    }
}

static int null_init(const BineCoreApi *core_api) {
    if (core_api == NULL || core_api->abi_version != BINE_FRONTEND_ABI_VERSION ||
        core_api->struct_size < sizeof(BineCoreApi)) {
        return -1;
    }
    init_tables();
    g_core = core_api;
    if (core_api->register_guest_memory != NULL) {
        core_api->register_guest_memory(&g_mem_ops);
    }
    if (core_api->set_game_hints != NULL) {
        core_api->set_game_hints(&g_game_hints);
    }
    g_initialized = 1;
    return 0;
}

static void null_shutdown(void) {
    g_initialized = 0;
    g_core = NULL;
}

static int null_load_image(const BineFrontendImageDesc *desc) {
    if (!g_initialized || desc == NULL || desc->struct_size < sizeof(BineFrontendImageDesc)) {
        return -1;
    }
    return 0;
}

static int null_run(int argc, char **argv) {
    (void)argc;
    (void)argv;
    return g_initialized ? 0 : -1;
}

static int null_handle_fault(void *ucontext, void *fault_address) {
    (void)ucontext;
    (void)fault_address;
    return 0;
}

static int null_poll_input(void) {
    return 0;
}

static const BineGuestMemoryOps *null_get_memory_ops(void) {
    init_tables();
    return &g_mem_ops;
}

static const BineGameHints *null_get_game_hints(void) {
    init_tables();
    return &g_game_hints;
}

BINE_API_EXPORT const BineFrontendModule *BineFrontendGetModule(uint32_t sdk_abi_version) {
    if (sdk_abi_version == 0u || sdk_abi_version > BINE_FRONTEND_ABI_VERSION) {
        return NULL;
    }
    init_tables();
    bine_frontend_module_init(&g_module);
    g_module.frontend_id = "null";
    g_module.frontend_name = "Null Reference Frontend";
    g_module.frontend_version = 1u;
    g_module.init = null_init;
    g_module.shutdown = null_shutdown;
    g_module.load_image = null_load_image;
    g_module.run = null_run;
    g_module.handle_fault = null_handle_fault;
    g_module.poll_input = null_poll_input;
    g_module.get_memory_ops = null_get_memory_ops;
    g_module.get_game_hints = null_get_game_hints;
    return &g_module;
}
