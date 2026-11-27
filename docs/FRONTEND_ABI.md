# `FRONTEND_ABI` — Platform Frontend C99 ABI (`include/bine/frontend.h`)

> **Russian version:** [FRONTEND_ABI.ru.md](FRONTEND_ABI.ru.md)

`include/bine/frontend.h` defines the C99 binary contract between the platform-neutral `bine` core and a platform/CPU frontend module (such as `bine-ps4` or an external frontend runtime).

## 1. Entry Point: `BineFrontendGetModule`

Every frontend shared library exports `BINE_FRONTEND_ENTRY_SYMBOL` (`"BineFrontendGetModule"`):

```c
BINE_API_EXPORT const BineFrontendModule *BineFrontendGetModule(uint32_t sdk_abi_version);
```

- If `sdk_abi_version == 0u` or `sdk_abi_version > BINE_FRONTEND_ABI_VERSION` (`1u`), return `NULL`.
- Otherwise, return a pointer to a static/module-lifetime `BineFrontendModule` initialized with `bine_frontend_module_init(&mod)`.

## 2. Module Lifecycle

The host drives the frontend through a strict lifecycle:

```
BineFrontendGetModule(sdk_abi_version)
  └─> init(core_api)
        ├─> [optional] core_api->register_guest_memory(&mem_ops)
        ├─> [optional] core_api->set_game_hints(&hints)
        ├─> [optional] core_api->register_mod_host(&mod_host)
        └─> load_image(&image_desc)
              └─> run(argc, argv)
                    └─> shutdown()
```

1. **`init(const BineCoreApi *core_api)`**: Validates `core_api`, caches needed service pointers (`log_sink`, `env_ops`, `system_ops`, `shader_core_api`, etc.), and registers frontend services (`register_guest_memory`, `set_game_hints`). Returns `0` on success.
2. **`load_image(const BineFrontendImageDesc *desc)`**: Loads/maps the target executable or game image described by `desc`. Returns `0` on success.
3. **`run(int argc, char **argv)`**: Enters the frontend execution loop. Returns process exit code (`0` on success).
4. **`shutdown(void)`**: Releases frontend resources and detaches from `core_api`. After `shutdown()`, the host must not invoke module callbacks unless re-initialized.

Optional runtime hooks on `BineFrontendModule`: `handle_fault`, `poll_input`, `get_memory_ops`, `get_game_hints`, `get_mod_host_ops`, `get_runtime_services`.

## 3. Versioning Policy (`struct_size` + `abi_version`)

Every ABI struct begins with:
```c
uint32_t struct_size;
uint32_t abi_version;
```
- **Initialization:** Always zero-initialize structs with the provided `bine_*_init()` helper (e.g. `bine_core_api_init`, `bine_frontend_module_init`, `bine_guest_memory_ops_init`). This sets `struct_size = sizeof(T)` and `abi_version = BINE_FRONTEND_ABI_VERSION`.
- **Validation:** Receivers must check `ptr != NULL`, `ptr->abi_version == BINE_FRONTEND_ABI_VERSION` (or supported range), and `ptr->struct_size >= expected_min_size`.
- **Additive Evolution:** New fields are appended to the end of structs within the same `abi_version`; older binaries with a smaller `struct_size` remain compatible if receivers check `struct_size` before reading tail fields. Breaking layout changes bump `BINE_FRONTEND_ABI_VERSION`.
- **32/64-bit Parity:** All pointer fields use `BINE_PTR_FIELD(type, name)` (8-byte slots), and `bool` is forbidden.

## 4. `const char *` String Ownership Rules

- **Frontend-owned strings (`BineFrontendModule::frontend_id`, `frontend_name`, `BineReplacementShaderDesc`, `BineNamedCodeDesc`):** Must remain valid for the lifetime of the module (or until `shutdown()`). Use static string literals or module-lifetime storage.
- **Host-owned input strings (`BineFrontendImageDesc::image_path`, `title_id`, `user_dir`, `game_dir`, `run(argc, argv)`):** Valid only during the `load_image()` or `run()` call. The frontend must copy any string it needs to retain after `load_image()` returns.
- **Fixed-size inline buffers (`BineGameHints::title_id[32]`, `region[16]`, `profile_name[64]`):** Copied by value inside the struct; must be NUL-terminated.

## 5. Thread Safety

- **Lifecycle calls (`BineFrontendGetModule`, `init`, `load_image`, `run`, `shutdown`):** Invoked sequentially by the host; no concurrent calls to these entry points.
- **Memory & fault hot paths (`BineGuestMemoryOps` & `BineFrontendModule::handle_fault`):** Called concurrently from GPU command decoder, worker, and guest threads. All `BineGuestMemoryOps` callbacks (`is_mapped`, `vma_info`, `region_info`, `direct_phys`, `memory_generation`, `read_guest`, `write_guest`, `set_trap`, `trap_reasons`, `trap_covered`) MUST be thread-safe. `fault_recover_slot()` MUST return a per-thread (`thread_local`) `void **` slot.
- **Logging (`BineCoreApi::log_message`, `BineLogSink`):** Thread-safe; may be called from any thread.

## 6. Reference Example

See [`examples/frontend_null/`](../examples/frontend_null/) for a minimal C99 implementation of `BineFrontendGetModule`, `BineGuestMemoryOps`, and `BineGameHints`.
