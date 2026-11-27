# `FRONTEND_ABI` — C99 ABI платформенных фронтендов (`include/bine/frontend.h`)

> **English version:** [FRONTEND_ABI.md](FRONTEND_ABI.md)

`include/bine/frontend.h` задаёт бинарный контракт на C99 между платформенно-независимым ядром `bine` и модулем платформенного/CPU-фронтенда (например, `bine-ps4` или внешним рантаймом).

## 1. Точка входа: `BineFrontendGetModule`

Разделяемая библиотека фронтенда экспортирует символ `BINE_FRONTEND_ENTRY_SYMBOL` (`"BineFrontendGetModule"`):

```c
BINE_API_EXPORT const BineFrontendModule *BineFrontendGetModule(uint32_t sdk_abi_version);
```

- Если `sdk_abi_version == 0u` или `sdk_abi_version > BINE_FRONTEND_ABI_VERSION` (`1u`), верните `NULL`.
- Иначе верните указатель на статическую структуру `BineFrontendModule` со временем жизни модуля, инициализированную через `bine_frontend_module_init(&mod)`.

## 2. Жизненный цикл модуля

Хост управляет фронтендом в строгом порядке:

```
BineFrontendGetModule(sdk_abi_version)
  └─> init(core_api)
        ├─> [опционально] core_api->register_guest_memory(&mem_ops)
        ├─> [опционально] core_api->set_game_hints(&hints)
        ├─> [опционально] core_api->register_mod_host(&mod_host)
        └─> load_image(&image_desc)
              └─> run(argc, argv)
                    └─> shutdown()
```

1. **`init(const BineCoreApi *core_api)`**: Проверяет `core_api`, сохраняет нужные указатели сервисов (`log_sink`, `env_ops`, `system_ops`, `shader_core_api` и т.д.) и регистрирует интерфейсы фронтенда (`register_guest_memory`, `set_game_hints`). Возвращает `0` при успехе.
2. **`load_image(const BineFrontendImageDesc *desc)`**: Загружает/отображает образ игры или исполняемый файл по описанию `desc`. Возвращает `0` при успехе.
3. **`run(int argc, char **argv)`**: Запускает основной цикл исполнения фронтенда. Возвращает код выхода (`0` при успехе).
4. **`shutdown(void)`**: Освобождает ресурсы фронтенда и отсоединяется от `core_api`. После `shutdown()` хост не должен вызывать методы модуля без повторного `init()`.

Дополнительные хуки `BineFrontendModule`: `handle_fault`, `poll_input`, `get_memory_ops`, `get_game_hints`, `get_mod_host_ops`, `get_runtime_services`.

## 3. Политика версионирования (`struct_size` + `abi_version`)

Каждая ABI-структура начинается с полей:
```c
uint32_t struct_size;
uint32_t abi_version;
```
- **Инициализация:** Всегда обнуляйте и инициализируйте структуры соответствующим хелпером `bine_*_init()` (например, `bine_core_api_init`, `bine_frontend_module_init`, `bine_guest_memory_ops_init`). Он устанавливает `struct_size = sizeof(T)` и `abi_version = BINE_FRONTEND_ABI_VERSION`.
- **Проверка:** Получатель обязан проверять `ptr != NULL`, `ptr->abi_version == BINE_FRONTEND_ABI_VERSION` и `ptr->struct_size >= минимальный_ожидаемый_размер`.
- **Расширение ABI:** Новые поля добавляются только в конец структур в рамках одной `abi_version`; получатель проверяет `struct_size` перед чтением хвостовых полей. Несовместимые изменения увеличивают `BINE_FRONTEND_ABI_VERSION`.
- **32/64-битная совместимость:** Все указатели обёрнуты в `BINE_PTR_FIELD(type, name)` (8-байтовый слот), тип `bool` запрещён.

## 4. Правила владения строками `const char *`

- **Строки фронтенда (`BineFrontendModule::frontend_id`, `frontend_name`, `BineReplacementShaderDesc`, `BineNamedCodeDesc`):** Должны оставаться валидными на всё время жизни модуля (или до `shutdown()`). Используйте строковые литералы или статическое хранилище.
- **Строки хоста (`BineFrontendImageDesc::image_path`, `title_id`, `user_dir`, `game_dir`, `run(argc, argv)`):** Валидны только на время вызова `load_image()` или `run()`. Если строка нужна после возврата из `load_image()`, фронтенд обязан сделать копию.
- **Встроенные буферы фиксированного размера (`BineGameHints::title_id[32]`, `region[16]`, `profile_name[64]`):** Копируются по значению и должны быть NUL-терминированы.

## 5. Потокобезопасность

- **Методы жизненного цикла (`BineFrontendGetModule`, `init`, `load_image`, `run`, `shutdown`):** Вызываются хостом последовательно, без гонок.
- **Горячий путь памяти и обработчик сбоев (`BineGuestMemoryOps` и `BineFrontendModule::handle_fault`):** Вызываются конкурентно из потоков GPU-декодера, воркеров и гостевых потоков. Все функции `BineGuestMemoryOps` (`is_mapped`, `vma_info`, `region_info`, `direct_phys`, `memory_generation`, `read_guest`, `write_guest`, `set_trap`, `trap_reasons`, `trap_covered`) ДОЛЖНЫ быть потокобезопасными. `fault_recover_slot()` ОБЯЗАН возвращать per-thread (`thread_local`) слот `void **`.
- **Логирование (`BineCoreApi::log_message`, `BineLogSink`):** Потокобезопасно, можно вызывать из любого потока.

## 6. Эталонный пример

Минимальная реализация `BineFrontendGetModule`, `BineGuestMemoryOps` и `BineGameHints` на C99 находится в [`examples/frontend_null/`](../examples/frontend_null/).
