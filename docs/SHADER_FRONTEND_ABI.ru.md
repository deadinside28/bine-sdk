# `SHADER_FRONTEND_ABI` — C99 ABI внешних шейдерных фронтендов (`include/bine/shader_frontend_abi.h`)

> **English version:** [SHADER_FRONTEND_ABI.md](SHADER_FRONTEND_ABI.md)

`include/bine/shader_frontend_abi.h` задаёт стабильный бинарный контракт на C99 между платформенно-независимым шейдерным ядром `bine` (`bine_shader_core`) и любым внешним шейдерным фронтендом (например, `bine-ps4` GCN или не-GCN фронтендом Wave32/DXIL).

Все структуры ABI являются POD, начинаются с `struct_size` и `abi_version`, не используют `bool` и выравнивают указатели до 8-байтовых слотов через `BINE_PTR_FIELD`, обеспечивая одинаковую раскладку на 32- и 64-битных платформах.

## 1. Точка входа и `BineShaderFrontendVtable`

Разделяемая библиотека внешнего шейдерного фронтенда экспортирует символ `BINE_SHADER_FRONTEND_ENTRY_SYMBOL` (`"BineShaderFrontendGetVtable"`):

```c
BINE_API_EXPORT const BineShaderFrontendVtable *BineShaderFrontendGetVtable(void);
```

`BineShaderFrontendVtable` (56 байт, `BINE_SHADER_FRONTEND_ABI_VERSION = 1`):

| Поле | Обязательность | Назначение |
|---|---|---|
| `struct_size`, `abi_version` | Да | Инициализируются через `bine_shader_frontend_vtable_init(&vt)`. |
| `frontend_name` | Да | Статический ASCII/UTF-8 идентификатор (например, `"synth-non-gcn-minimal"`). |
| `get_register_model` | Да | Заполняет `BineShaderRegisterModel` для запрошенного `wave_size` (32 или 64). Возвращает не ноль при успехе. |
| `describe_stage` | Рекомендуется | Извлекает метаданные стадии (`BineShaderStageDesc`: стадия, `wave_size`, `program_hash`, маски I/O, `workgroup_size`, `register_model`) без полной постройки IR. |
| `translate_to_ir` | Да | Транслирует байткод гостя в нейтральный CFG + SSA IR через `BineShaderFrontendBuildContext *` (передаётся в `void *core_ir_builder`) и заполняет `BineShaderResourceDesc`. Возвращает не ноль при успехе. |
| `scan_archive_shaders` | Опционально | Сканирует архивы шейдеров платформы для фоновой GPL-прекомпиляции через `BineShaderArchiveScanCallbacks`. |
| `user_data` | Опционально | Непрозрачный указатель контекста фронтенда. |

### Не-GCN модели регистров (без `EXEC`)

В отличие от GCN (где есть `EXEC`, `SCC`/`cond`, `VCC`/`carry`), не-GCN ISA не обязаны моделировать аппаратные регистры маски исполнения. Укажите:
- `exec_var = BINE_SHADER_FRONTEND_INVALID_VAR` (`0xFFFFu`)
- `cond_var = BINE_SHADER_FRONTEND_INVALID_VAR`
- `carry_var = BINE_SHADER_FRONTEND_INVALID_VAR`
- `aux_var = BINE_SHADER_FRONTEND_INVALID_VAR`

Банки скалярных/uniform- и векторных регистров описываются в `banks[0..bank_count-1]` (`BINE_SHADER_FRONTEND_MAX_REG_BANKS = 8`).

## 2. `BineShaderCoreApi` и `BineShaderFrontendBuildContext`

При вызове `translate_to_ir` ядро передаёт `BineShaderFrontendBuildContext *` через параметр `core_ir_builder`:

- `api` (`const BineShaderCoreApi *`): таблица функций нейтрального ядра (`bine_shader_core_get_api()`).
- `cfg` (`BineShaderCfgHandle`): непрозрачный хэндл CFG для текущего шейдера.
- `ir` (`BineShaderIrHandle`): непрозрачный хэндл SSA IR для текущего шейдера.
- `reg_model` (`const BineShaderRegisterModel *`): модель регистров от `get_register_model`.
- `stage_iface` (`BineShaderStageInterface *`): интерфейс стадии.

Типовой порядок работы внутри `translate_to_ir`:
1. Построение CFG: `api->cfg_build(ctx->cfg, flow, count, ...)` → `cfg_compute_dominators` → `cfg_find_loops` → `cfg_structure` (и при необходимости `cfg_analyze_exec` / `cfg_lift_exec` для ISA с маской `EXEC`).
2. Подготовка блоков IR: `api->ir_prepare_blocks(ctx->ir, ctx->cfg, ...)`.
3. Эмиссия SSA-значений и инструкций: `api->ir_add_value`, `api->ir_add_inst`, `api->ir_add_mem`, `api->ir_set_value_var`, `api->ir_insert_phis`.
4. Заполнение нейтральных дескрипторов ресурсов `out_resources[0..*out_resource_count - 1]`.

Также `BineShaderCoreApi` предоставляет:
- Индекс def-use (`ir_uses_build`, `ir_uses_for_value`, `ir_uses_destroy`).
- Анализаторы motion/upscale-подсказок (`analyze_motion_plan`, `analyze_upscale`).
- Генератор нейтрального SPIR-V (`spv_emit`, `spv_module_ops`, `spv_builder_ops`, а также хуки `BineSpirvCustomEmitterVtable` в `BineSpirvEmitOptions`).

## 3. Радианная тригонометрия (`FSin` / `FCos`)

В нейтральном SSA IR (`BineShaderIrOp`) операции `BINE_IR_OP_FSIN` и `BINE_IR_OP_FCOS` принимают аргумент **в радианах** (в соответствии со SPIR-V `GLSL.std.450` `Sin`/`Cos`).
- **GCN-фронтенды** обязаны домножать входные значения (измеряемые в оборотах) на `2*pi` перед эмиссией `BINE_IR_OP_FSIN` / `BINE_IR_OP_FCOS`.
- **Не-GCN фронтенды**, чья ISA уже работает в радианах, эмитируют `BINE_IR_OP_FSIN` / `BINE_IR_OP_FCOS` напрямую без масштабирования.

## 4. Явные `BineShaderAtomicOp` и `BineShaderImageQueryOp`

Нейтральный эмиттер SPIR-V **не** требует разбора строковых мнемоник ISA для атомарных операций и запросов к изображениям. Вместо этого заполняйте поля `BineShaderMemInfo` явно перед вызовом `api->ir_add_mem(ir, &mem, NULL)`:

- **Атомарные операции (`BINE_IR_OP_BUFFER_ATOMIC`, `BINE_IR_OP_IMAGE_ATOMIC`, `BINE_IR_OP_SHARED_ATOMIC`):**
  - Установите `mem.atomic_op` в одно из значений `BineShaderAtomicOp` (`BINE_SHADER_ATOMIC_ADD`, `SUB`, `SWAP`, `CMP_SWAP`, `SMIN`, `UMIN`, `SMAX`, `UMAX`, `AND`, `OR`, `XOR`, `INC`, `DEC`, `FMIN`, `FMAX`, `FADD`).
  - Установите `mem.return_old` в ненулевое значение, если инструкция возвращает старое значение.
- **Запросы к изображениям и счётчикам (`BINE_IR_OP_IMAGE_QUERY`):**
  - Установите `mem.image_query_op` в одно из значений `BineShaderImageQueryOp` (`BINE_SHADER_IMAGE_QUERY_RESINFO`, `BINE_SHADER_IMAGE_QUERY_LOD`, `BINE_SHADER_IMAGE_QUERY_ORDERED_COUNT`).

## 5. Правила времени жизни и владения (Lifetime & Ownership)

- **`BineShaderFrontendVtable`:** Возвращается из `BineShaderFrontendGetVtable()` и должен оставаться валидным на всё время загрузки разделяемой библиотеки (обычно `static const`).
- **Строки (`frontend_name`, `BineShaderRegBankDesc::name_prefix`):** Указатели `const char *` принадлежат фронтенду и должны оставаться валидными, пока используется vtable или `BineShaderRegisterModel` (рекомендуются строковые литералы).
- **Непрозрачные хэндлы (`BineShaderCfgHandle`, `BineShaderIrHandle`, `BineShaderIrUsesHandle`):** Принадлежат создавшей их стороне (`cfg_create`/`cfg_destroy`, `ir_create`/`ir_destroy`, `ir_uses_build`/`ir_uses_destroy`). Внутри `translate_to_ir` хэндлы `ctx->cfg` и `ctx->ir` принадлежат ядру (`bine_shader_core_compile_with_frontend` освобождает их после `spv_emit`); фронтенд **не** должен их уничтожать.
- **Буферы вызывающей стороны (`out_resources`, `err_buf`, `spirv_sink`):** `out_resources` выделяется вызывающей стороной размером `max_resources`. Данные в `BineSpvWordsSinkFn` и `BineStrSinkFn` валидны только на время синхронного вызова callback; при необходимости сохраните копию.

## 6. Эталонный пример

Полный C99-пример не-GCN фронтенда находится в [`examples/shader_frontend_minimal/`](../examples/shader_frontend_minimal/): он экспортирует `BineShaderFrontendGetVtable`, задаёт модель регистров Wave32 без `EXEC`, эмитирует радианные `BINE_IR_OP_FSIN`/`BINE_IR_OP_FCOS` и явный `BINE_SHADER_ATOMIC_ADD` через `BineShaderMemInfo::atomic_op`.
