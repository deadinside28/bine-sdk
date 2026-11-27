/* SPDX-FileCopyrightText: Copyright 2026 bine contributors
 * SPDX-License-Identifier: 0BSD
 *
 * Minimal C99 non-GCN shader frontend example implementing `BineShaderFrontendGetVtable`.
 *
 * Demonstrates a synthetic Wave32 scalar+vector ISA with:
 *   - No hardware EXEC mask (`exec_var == BINE_SHADER_FRONTEND_INVALID_VAR`)
 *   - Radian trigonometry (`BINE_IR_OP_FSIN`, `BINE_IR_OP_FCOS`) without GCN 1/(2*pi) scaling
 *   - Explicit atomic op metadata (`BINE_SHADER_ATOMIC_ADD` via `BineShaderMemInfo::atomic_op`)
 */
#include <bine/shader_frontend_abi.h>

/* Synthetic 32-bit little-endian instruction encoding:
 *   bits [31:24] opcode
 *   bits [23:16] dst register
 *   bits [15:8]  src0 register
 *   bits [7:0]   src1 register / resource slot
 */
enum {
    SYNTH_OP_NOP        = 0x00u,
    SYNTH_OP_FSIN       = 0x01u,
    SYNTH_OP_FCOS       = 0x02u,
    SYNTH_OP_ATOMIC_ADD = 0x03u,
    SYNTH_OP_END        = 0x04u
};

enum {
    SYNTH_MAX_INSTS = 64u
};

static uint32_t read_u32_le(const uint8_t *p) {
    return ((uint32_t)p[0]) | ((uint32_t)p[1] << 8u) | ((uint32_t)p[2] << 16u) |
           ((uint32_t)p[3] << 24u);
}

static uint64_t fnv1a_64(const void *data, uint64_t size) {
    const uint8_t *bytes = (const uint8_t *)data;
    uint64_t h = 14695981039346656037ULL;
    uint64_t i;
    for (i = 0u; i < size; ++i) {
        h ^= (uint64_t)bytes[i];
        h *= 1099511628211ULL;
    }
    return h;
}

static int synth_get_register_model(uint32_t wave_size, BineShaderRegisterModel *out_model) {
    if (out_model == NULL) {
        return 0;
    }
    bine_shader_register_model_init(out_model);
    out_model->native_wave_size = (wave_size == 64u) ? 64u : 32u;
    /* Non-GCN ISA: no hardware EXEC/cond/carry/aux registers. */
    out_model->exec_var = BINE_SHADER_FRONTEND_INVALID_VAR;
    out_model->cond_var = BINE_SHADER_FRONTEND_INVALID_VAR;
    out_model->carry_var = BINE_SHADER_FRONTEND_INVALID_VAR;
    out_model->aux_var = BINE_SHADER_FRONTEND_INVALID_VAR;

    out_model->bank_count = 2u;
    out_model->banks[0].id = 0u;
    out_model->banks[0].is_uniform = 1u;
    out_model->banks[0].count = 16u;
    out_model->banks[0].base_var = 0u;
    out_model->banks[0].value_type = BINE_SHADER_TYPE_U32;
    out_model->banks[0].name_prefix = "u";

    out_model->banks[1].id = 1u;
    out_model->banks[1].is_uniform = 0u;
    out_model->banks[1].count = 32u;
    out_model->banks[1].base_var = 16u;
    out_model->banks[1].value_type = BINE_SHADER_TYPE_F32;
    out_model->banks[1].name_prefix = "r";

    out_model->total_vars = 48u;
    return 1;
}

static int synth_describe_stage(const void *code_bytes, uint64_t code_size, uint32_t stage_hint,
                                BineShaderStageDesc *out_desc) {
    const uint8_t *bytes = (const uint8_t *)code_bytes;
    uint32_t inst_count;
    uint32_t i;

    if (code_bytes == NULL || code_size < 4u || (code_size % 4u) != 0u || out_desc == NULL) {
        return 0;
    }

    bine_shader_stage_desc_init(out_desc);
    out_desc->stage = (stage_hint <= (uint32_t)BINE_SHADER_STAGE_TESS_EVAL)
                          ? stage_hint
                          : (uint32_t)BINE_SHADER_STAGE_COMPUTE;
    out_desc->wave_size = 32u;
    out_desc->program_hash = fnv1a_64(code_bytes, code_size);
    if (out_desc->stage == (uint32_t)BINE_SHADER_STAGE_COMPUTE) {
        out_desc->workgroup_size[0] = 32u;
        out_desc->workgroup_size[1] = 1u;
        out_desc->workgroup_size[2] = 1u;
    }

    inst_count = (uint32_t)(code_size / 4u);
    for (i = 0u; i < inst_count; ++i) {
        const uint32_t word = read_u32_le(bytes + (size_t)i * 4u);
        const uint32_t op = (word >> 24u) & 0xFFu;
        const uint32_t dst = (word >> 16u) & 0xFFu;
        if (op == SYNTH_OP_FSIN || op == SYNTH_OP_FCOS) {
            out_desc->output_mask |= (1u << (dst & 31u));
        }
    }

    return synth_get_register_model(out_desc->wave_size, &out_desc->register_model);
}

static uint32_t emit_entry_reg(const BineShaderCoreApi *api, BineShaderIrHandle ir, uint32_t var,
                               uint32_t type, uint8_t uniform) {
    return api->ir_add_value(ir, type, uniform, (uint8_t)BINE_IR_VALUE_ENTRY, var, 0u);
}

static int synth_translate_to_ir(const void *code_bytes, uint64_t code_size, uint32_t stage_hint,
                                 void *core_ir_builder, BineShaderResourceDesc *out_resources,
                                 uint32_t max_resources, uint32_t *out_resource_count) {
    BineShaderFrontendBuildContext *ctx = (BineShaderFrontendBuildContext *)core_ir_builder;
    const BineShaderCoreApi *api;
    const uint8_t *bytes = (const uint8_t *)code_bytes;
    BineCfgFlowInst flow[SYNTH_MAX_INSTS];
    uint32_t cfg_blocks[SYNTH_MAX_INSTS];
    uint32_t inst_count;
    uint32_t i;
    uint32_t ir_block;
    uint32_t has_atomic = 0u;
    uint32_t atomic_slot = 0u;
    char err_buf[128];
    uint32_t err_pc = 0u;

    (void)stage_hint;

    if (out_resource_count != NULL) {
        *out_resource_count = 0u;
    }
    if (code_bytes == NULL || code_size < 4u || (code_size % 4u) != 0u || ctx == NULL) {
        return 0;
    }
    if (ctx->struct_size < sizeof(BineShaderFrontendBuildContext) || ctx->api == NULL ||
        ctx->cfg == NULL || ctx->ir == NULL) {
        return 0;
    }

    api = ctx->api;
    if (api->cfg_build == NULL || api->cfg_compute_dominators == NULL ||
        api->cfg_find_loops == NULL || api->cfg_structure == NULL ||
        api->ir_prepare_blocks == NULL || api->ir_add_value == NULL ||
        api->ir_add_inst == NULL || api->ir_add_mem == NULL) {
        return 0;
    }

    inst_count = (uint32_t)(code_size / 4u);
    if (inst_count > SYNTH_MAX_INSTS) {
        return 0;
    }

    memset(flow, 0, sizeof(flow));
    for (i = 0u; i < inst_count; ++i) {
        const uint32_t word = read_u32_le(bytes + (size_t)i * 4u);
        const uint32_t op = (word >> 24u) & 0xFFu;
        flow[i].length = 4u;
        flow[i].exec_op = (uint8_t)BINE_CFG_EXEC_NONE;
        if (op == SYNTH_OP_END || i + 1u == inst_count) {
            flow[i].kind = (uint8_t)BINE_CFG_FLOW_END_PROGRAM;
            flow[i].branch_cond = (uint8_t)BINE_CFG_BRANCH_END;
        } else {
            flow[i].kind = (uint8_t)BINE_CFG_FLOW_NORMAL;
            flow[i].branch_cond = (uint8_t)BINE_CFG_BRANCH_NONE;
        }
    }

    if (api->cfg_build(ctx->cfg, flow, inst_count, err_buf, (uint32_t)sizeof(err_buf), &err_pc) ==
            0 ||
        api->cfg_compute_dominators(ctx->cfg, err_buf, (uint32_t)sizeof(err_buf)) == 0 ||
        api->cfg_find_loops(ctx->cfg, err_buf, (uint32_t)sizeof(err_buf)) == 0 ||
        api->cfg_structure(ctx->cfg, err_buf, (uint32_t)sizeof(err_buf)) == 0) {
        return 0;
    }

    if (api->ir_prepare_blocks(ctx->ir, ctx->cfg, cfg_blocks, SYNTH_MAX_INSTS, err_buf,
                               (uint32_t)sizeof(err_buf)) == 0) {
        return 0;
    }

    ir_block = 0u;
    for (i = 0u; i < inst_count; ++i) {
        const uint32_t word = read_u32_le(bytes + (size_t)i * 4u);
        const uint32_t op = (word >> 24u) & 0xFFu;
        const uint32_t dst = (word >> 16u) & 0xFFu;
        const uint32_t src0 = (word >> 8u) & 0xFFu;
        const uint32_t src1 = word & 0xFFu;
        const uint32_t pc = i * 4u;

        if (op == SYNTH_OP_FSIN || op == SYNTH_OP_FCOS) {
            /* Non-GCN ISA uses radians directly; emit FSin/FCos without GCN 1/(2*pi) scale. */
            const uint32_t arg =
                emit_entry_reg(api, ctx->ir, 16u + (src0 & 31u), BINE_SHADER_TYPE_F32, 0u);
            const uint16_t ir_op =
                (op == SYNTH_OP_FSIN) ? (uint16_t)BINE_IR_OP_FSIN : (uint16_t)BINE_IR_OP_FCOS;
            const uint32_t res = api->ir_add_inst(ctx->ir, ir_block, ir_op,
                                                  (uint8_t)BINE_SHADER_TYPE_F32, 0u, &arg, 1u, 0u,
                                                  0u, pc);
            if (api->ir_set_value_var != NULL) {
                api->ir_set_value_var(ctx->ir, res, 16u + (dst & 31u));
            }
        } else if (op == SYNTH_OP_ATOMIC_ADD) {
            BineShaderMemInfo mem;
            uint32_t args[2];
            uint32_t mem_idx;
            uint32_t res;

            memset(&mem, 0, sizeof(mem));
            mem.kind = (uint8_t)BINE_IR_MEM_BUFFER_ATOMIC;
            mem.space = (uint8_t)BINE_IR_MEM_SPACE_GLOBAL;
            mem.access = (uint8_t)BINE_IR_MEM_ACCESS_ATOMIC;
            mem.words = 1u;
            mem.data_words = 1u;
            mem.size = 4u;
            mem.address_arg = 0u;
            mem.address_words = 1u;
            mem.data_arg = 1u;
            mem.exec_arg = BINE_SHADER_NO_ARG;
            mem.index_arg = BINE_SHADER_NO_ARG;
            mem.offset_arg = BINE_SHADER_NO_ARG;
            mem.soffset_arg = BINE_SHADER_NO_ARG;
            mem.resource_arg = 1u;
            mem.sampler_arg = BINE_SHADER_NO_ARG;
            mem.atomic_op = (uint8_t)BINE_SHADER_ATOMIC_ADD;
            mem.return_old = 1u;
            mem.resource_slot_plus1 = (src1 < 255u) ? (uint8_t)(src1 + 1u) : 0u;
            mem.group = src1;
            mem.flags = (uint32_t)BINE_IR_MEM_OFFEN;

            args[0] = emit_entry_reg(api, ctx->ir, 16u + (src0 & 31u), BINE_SHADER_TYPE_U32, 0u);
            args[1] = emit_entry_reg(api, ctx->ir, src1 & 15u, BINE_SHADER_TYPE_U32, 1u);
            mem_idx = api->ir_add_mem(ctx->ir, &mem, NULL);
            res = api->ir_add_inst(ctx->ir, ir_block, (uint16_t)BINE_IR_OP_BUFFER_ATOMIC,
                                   (uint8_t)BINE_SHADER_TYPE_U32, 0u, args, 2u, mem_idx, 0u, pc);
            if (api->ir_set_value_var != NULL) {
                api->ir_set_value_var(ctx->ir, res, 16u + (dst & 31u));
            }
            has_atomic = 1u;
            atomic_slot = src1;
        } else if (op == SYNTH_OP_END) {
            break;
        }
    }

    if (has_atomic && out_resources != NULL && out_resource_count != NULL && max_resources >= 1u) {
        bine_shader_resource_desc_init(&out_resources[0]);
        out_resources[0].slot = atomic_slot;
        out_resources[0].kind = (uint32_t)BINE_SHADER_RESOURCE_STORAGE_BUF;
        out_resources[0].usage_mask = (uint32_t)BINE_SHADER_USAGE_ATOMIC;
        *out_resource_count = 1u;
    }

    return 1;
}

static const BineShaderFrontendVtable g_synth_vtable = {
    (uint32_t)sizeof(BineShaderFrontendVtable),
    BINE_SHADER_FRONTEND_ABI_VERSION,
    "synth-non-gcn-minimal",
    synth_get_register_model,
    synth_describe_stage,
    synth_translate_to_ir,
    NULL,
    NULL
};

BINE_API_EXPORT const BineShaderFrontendVtable *BineShaderFrontendGetVtable(void) {
    return &g_synth_vtable;
}
