<p align="left">
  <a href="https://discord.gg/hgdauHFrM">
    <img src="https://img.shields.io/badge/Discord-%D0%9D%D0%B0%D1%88%20%D1%81%D0%B5%D1%80%D0%B2%D0%B5%D1%80-5865F2?style=for-the-badge&logo=discord&logoColor=white" alt="Наш Discord-сервер" height="36" />
  </a>
</p>

# `bine-sdk` — Публичный C99 ABI, SDK фронтендов и модов (`0BSD`)

> **English version:** [README.md](README.md)

`bine-sdk` — публичный интерфейсный репозиторий экосистемы `bine` под разрешительной лицензией (`0BSD`). Он имеет **ноль зависимостей** от `bine` и `bine-ps4` и задаёт стабильную границу C99 ABI между ядром, платформенными фронтендами, модулями разработчиков и модами.

## Состав

- **Публичные C99 ABI-заголовки (`include/bine/` — все 10 заголовков):**
  - `base.h` — базовые макросы C99 ABI (`BINE_PTR_FIELD`, `BINE_API_EXPORT`, `BINE_STATIC_ASSERT`), `BineLogSink` и `BineEnvOps`
  - `sdk.h` — единый заголовок (`base.h`, `mod_api.h`, `dev_inspector.h`, `dev_module.h`, `frontend.h`, `shader_frontend_abi.h`)
  - `mod_api.h` — версионирование Mod API (`BINE_MOD_API_VERSION`, `BineModApiVersion`, `BineModApiInfo`)
  - `dev_inspector.h` — запросы семантики draw-вызовов и живые параметры инъекций (`BineDrawSemanticInfo`, `BineQueryDrawSemantics`)
  - `dev_module.h` — кроссплатформенный контракт внешних HLE/dev-модулей (`BineDevModuleEntry`, `BineDevHostApi`, `BB_DEV_MODULES`)
  - `frontend.h` — C99 ABI-контракт платформенных фронтендов (`BineFrontendGetModule`, `BineFrontendModule`, `BineGuestMemoryOps`, `BineCoreApi`; см. [docs/FRONTEND_ABI.ru.md](docs/FRONTEND_ABI.ru.md))
  - `shader_frontend_abi.h` — ABI внешнего шейдерного фронтенда (`BineShaderRegisterModel`, `BineShaderFrontendVtable`, `BineShaderCoreApi`, `BineSpirvBuilderOps`; см. [docs/SHADER_FRONTEND_ABI.ru.md](docs/SHADER_FRONTEND_ABI.ru.md))
  - `frame_plugin.h` — единый C99 ABI плагинов кадра (`BineFramePluginGetVtable`, Upscaler / RT Denoiser / Frame Gen, опциональный хук `query_required_vk_extensions`; см. [docs/FRAME_PIPELINE_AND_PLUGIN_API.ru.md](docs/FRAME_PIPELINE_AND_PLUGIN_API.ru.md)). Подключение внешнего плагина к хосту: `BINE_FRAME_PIPELINE_PLUGIN=/path/to/plugin.so` или ключ профиля `plugin=/path/to/plugin.so`.
  - `upscaler_backend_abi.h` — мост к внешнему апскейлер-бэкенду (`bine_upscaler_backend_v1_t`, 64-битный `frame_index_u64`)
  - `frame_pipeline_sdk.h` — *устаревший (legacy/deprecated)* заголовок совместимости v1 (`bine_frame_plugin_get_v1`)
- **Сборка и инструментарий (`CMakeLists.txt`, `bine-sdk.pc.in`, `tools/bine-mod-pack.py`):** таргет CMake `bine::sdk`, `pkg-config` (`bine-sdk.pc`), набор тестов ABI в CTest (C99/C++20) и автономная утилита Ed25519-подписи/упаковки модов (`keygen`, `sign`, `verify`, `pack`).
- **Эталонный пример фронтенда ([`examples/frontend_null/`](examples/frontend_null/)):** настоящий пример платформенного фронтенда на C99, реализующий `BineFrontendGetModule`, `BineGuestMemoryOps` и `BineGameHints` только через `include/bine/frontend.h`.
- **Пример не-GCN шейдерного фронтенда ([`examples/shader_frontend_minimal/`](examples/shader_frontend_minimal/)):** минимальный C99-фронтенд, реализующий `BineShaderFrontendGetVtable`, модель регистров Wave32 без `EXEC`, радианные `FSin`/`FCos` и явный `BINE_SHADER_ATOMIC_ADD` только через `include/bine/shader_frontend_abi.h`.
- **Минимальный пример dev-модуля ([`examples/frontend_minimal/`](examples/frontend_minimal/)):** устаревший (legacy) каркас PS4 dev-модуля / HLE-заглушки на C99 (`sdk.h`, `mod_api.h`, `dev_inspector.h`, `dev_module.h`, `BINE_DECLARE_MODULE`) без `#include` внутренних C++-заголовков ядра.
- **Пример C99-плагина апскейлера ([`examples/plugin_upscaler_passthrough/`](examples/plugin_upscaler_passthrough/)):** минимальный C99-плагин, реализующий `BineFramePluginGetVtable` из `include/bine/frame_plugin.h`.
- **Примеры модов и документация ([`examples/mods/`](examples/mods/), [`docs/MODDING.md`](docs/MODDING.md), [`docs/DEV_SDK.md`](docs/DEV_SDK.md)):** эталонные примеры замены текстур, инъекций шейдеров (`*.inject.glsl`), пользовательских пост-проходов, Lua-хуков и подписанных Ed25519-пакетов.

## Лицензия

`bine-sdk` распространяется под лицензией **Zero-Clause BSD (`0BSD`)** — см. [LICENSE](LICENSE). Любые открытые или проприетарные фронтенды, плагины и моды могут подключать эти заголовки без копилефт-ограничений.

## Авторы и контрибьюторы

| Участник | Роль |
|---|---|
| [@deadinside28](https://github.com/deadinside28) | Автор проекта и мейнтейнер |
| [@claude](https://github.com/claude) (`Claude Opus 5.5 / Sonnet 5.5`) | Проектирование ABI и код-ревью |
| [Gemini 4](https://github.com/apps/gemini-code-assist) (`gemini-code-assist[bot]`) | Примеры SDK, проверка и документация |
| [DeepSeek](https://github.com/deepseek-ai) / [OpenAI Codex](https://github.com/apps/chatgpt-codex-connector) | Реализация и инструменты тестирования |

Подробнее: [AUTHORS.md](AUTHORS.md).

## Сообщество

- **Discord:** https://discord.gg/hgdauHFrM

## Поддержать проект

- **Boosty:** https://boosty.to/deadinside_28/donate
- **Lava.top:** https://app.lava.top/1588995932?tabId=donate
- **Tribute (Telegram):** https://web.tribute.tg/d/U8u
