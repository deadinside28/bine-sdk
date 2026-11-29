# `SHADER_FRONTEND_ABI` — External Shader Frontend C99 ABI (`include/bine/shader_frontend_abi.h`)

> **Russian version:** [SHADER_FRONTEND_ABI.ru.md](SHADER_FRONTEND_ABI.ru.md)

`include/bine/shader_frontend_abi.h` defines the stable C99 binary contract between the platform-neutral `bine` shader core (`bine_shader_core`) and any external shader frontend (such as `bine-ps4` GCN or a non-GCN Wave32/DXIL/SPIR-V-like frontend).

All ABI structs are plain-old-data (POD), start with `struct_size` and `abi_version`, avoid `bool`, and pad pointer fields to 8-byte slots via `BINE_PTR_FIELD` so 32-bit and 64-bit layouts match.

## 1. Entry Point & `BineShaderFrontendVtable`

An external shader frontend shared library exports a single C99 entry symbol (`BINE_SHADER_FRONTEND_ENTRY_SYMBOL = "BineShaderFrontendGetVtable"`):

```c
BINE_API_EXPORT const BineShaderFrontendVtable *BineShaderFrontendGetVtable(void);
```

`BineShaderFrontendVtable` (56 bytes, `BINE_SHADER_FRONTEND_ABI_VERSION = 1`):

| Field | Required | Description |
|---|---|---|
| `struct_size`, `abi_version` | Yes | Initialize with `bine_shader_frontend_vtable_init(&vt)`. |
| `frontend_name` | Yes | Static ASCII/UTF-8 identifier (e.g. `"synth-non-gcn-minimal"`). |
| `get_register_model` | Yes | Populates `BineShaderRegisterModel` for a requested `wave_size` (32 or 64). Returns non-zero on success. |
| `describe_stage` | Recommended | Decodes stage metadata (`BineShaderStageDesc`: stage, `wave_size`, `program_hash`, I/O masks, `workgroup_size`, `register_model`) without building full IR. |
| `translate_to_ir` | Yes | Translates guest shader bytes into neutral CFG + SSA IR using `BineShaderFrontendBuildContext *` (passed as `void *core_ir_builder`) and emits `BineShaderResourceDesc` entries. Returns non-zero on success. |
| `scan_archive_shaders` | Optional | Scans platform shader archives for background GPL precompilation via `BineShaderArchiveScanCallbacks`. |
| `user_data` | Optional | Opaque frontend context pointer. |

### Non-GCN Register Models (No `EXEC`)

Unlike GCN (which models `EXEC`, `SCC`/`cond`, `VCC`/`carry`), non-GCN ISAs do not require hardware execution-mask registers. Set:
- `exec_var = BINE_SHADER_FRONTEND_INVALID_VAR` (`0xFFFFu`)
- `cond_var = BINE_SHADER_FRONTEND_INVALID_VAR`
- `carry_var = BINE_SHADER_FRONTEND_INVALID_VAR`
- `aux_var = BINE_SHADER_FRONTEND_INVALID_VAR`

Describe scalar/uniform and vector/lane register banks in `banks[0..bank_count-1]` (`BINE_SHADER_FRONTEND_MAX_REG_BANKS = 8`).

## 2. `BineShaderCoreApi` & `BineShaderFrontendBuildContext`

During `translate_to_ir`, the core passes a `BineShaderFrontendBuildContext *` via `core_ir_builder`:

- `api` (`const BineShaderCoreApi *`): neutral core function table (`bine_shader_core_get_api()`).
- `cfg` (`BineShaderCfgHandle`): opaque CFG handle for this shader.
- `ir` (`BineShaderIrHandle`): opaque SSA IR handle for this shader.
- `reg_model` (`const BineShaderRegisterModel *`): register model returned by `get_register_model`.
- `stage_iface` (`BineShaderStageInterface *`): stage interface descriptors.

Typical translation flow inside `translate_to_ir`:
1. Build CFG: `api->cfg_build(ctx->cfg, flow, count, ...)` → `cfg_compute_dominators` → `cfg_find_loops` → `cfg_structure` (and optionally `cfg_analyze_exec` / `cfg_lift_exec` for predicated/EXEC ISAs).
2. Materialize IR blocks: `api->ir_prepare_blocks(ctx->ir, ctx->cfg, ...)`.
3. Emit SSA values and instructions: `api->ir_add_value`, `api->ir_add_inst`, `api->ir_add_mem`, `api->ir_set_value_var`, `api->ir_insert_phis`.
4. Return neutral resource descriptors in `out_resources[0..*out_resource_count - 1]`.

`BineShaderCoreApi` also exposes:
- Def-use queries (`ir_uses_build`, `ir_uses_for_value`, `ir_uses_destroy`).
- Motion & upscale plan analyzers (`analyze_motion_plan`, `analyze_upscale`).
- Neutral SPIR-V emission (`spv_emit`, `spv_module_ops`, `spv_builder_ops`, and optional `BineSpirvCustomEmitterVtable` hooks in `BineSpirvEmitOptions`).

## 3. Radian Trigonometry (`FSin` / `FCos`)

In the neutral SSA IR (`BineShaderIrOp`), `BINE_IR_OP_FSIN` and `BINE_IR_OP_FCOS` take **radians** directly (matching SPIR-V `GLSL.std.450` `Sin`/`Cos`).
- **GCN frontends** must multiply turn-based inputs by `2*pi` before emitting `BINE_IR_OP_FSIN` / `BINE_IR_OP_FCOS`.
- **Non-GCN frontends** whose ISA already uses radians emit `BINE_IR_OP_FSIN` / `BINE_IR_OP_FCOS` directly with no scaling.

## 4. Explicit `BineShaderAtomicOp` & `BineShaderImageQueryOp`

The neutral SPIR-V emitter does **not** require parsing ISA-specific mnemonic strings for atomics or image queries. Instead, populate `BineShaderMemInfo` explicitly before calling `api->ir_add_mem(ir, &mem, NULL)`:

- **Atomics (`BINE_IR_OP_BUFFER_ATOMIC`, `BINE_IR_OP_IMAGE_ATOMIC`, `BINE_IR_OP_SHARED_ATOMIC`):**
  - Set `mem.atomic_op` to a `BineShaderAtomicOp` value (`BINE_SHADER_ATOMIC_ADD`, `SUB`, `SWAP`, `CMP_SWAP`, `SMIN`, `UMIN`, `SMAX`, `UMAX`, `AND`, `OR`, `XOR`, `INC`, `DEC`, `FMIN`, `FMAX`, `FADD`).
  - Set `mem.return_old` to non-zero if the instruction returns the previous value.
- **Image / counter queries (`BINE_IR_OP_IMAGE_QUERY`):**
  - Set `mem.image_query_op` to a `BineShaderImageQueryOp` value (`BINE_SHADER_IMAGE_QUERY_RESINFO`, `BINE_SHADER_IMAGE_QUERY_LOD`, `BINE_SHADER_IMAGE_QUERY_ORDERED_COUNT`).

## 5. Lifetime & Ownership Rules

- **`BineShaderFrontendVtable`:** Returned by `BineShaderFrontendGetVtable()`. Must remain valid for the entire lifetime of the loaded shared library (typically a `static const` struct).
- **Strings (`frontend_name`, `BineShaderRegBankDesc::name_prefix`):** Read-only `const char *` owned by the frontend; must remain valid as long as the vtable or `BineShaderRegisterModel` is in use (prefer string literals).
- **Opaque Handles (`BineShaderCfgHandle`, `BineShaderIrHandle`, `BineShaderIrUsesHandle`):** Owned by whoever created them (`cfg_create`/`cfg_destroy`, `ir_create`/`ir_destroy`, `ir_uses_build`/`ir_uses_destroy`). Inside `translate_to_ir`, `ctx->cfg` and `ctx->ir` are owned by the core (`bine_shader_core_compile_with_frontend` destroys them after `spv_emit`); the frontend must **not** destroy them.
- **Caller Buffers (`out_resources`, `err_buf`, `spirv_sink`):** `out_resources` is caller-allocated up to `max_resources`. `BineSpvWordsSinkFn` and `BineStrSinkFn` pointers are valid only for the duration of the synchronous callback invocation; copy data if needed beyond the call.

## 6. Reference Example

See [`examples/shader_frontend_minimal/`](../examples/shader_frontend_minimal/) for a complete C99 non-GCN shader frontend implementing `BineShaderFrontendGetVtable`, a Wave32 register model without `EXEC`, radian `BINE_IR_OP_FSIN`/`BINE_IR_OP_FCOS`, and explicit `BINE_SHADER_ATOMIC_ADD` via `BineShaderMemInfo::atomic_op`.
