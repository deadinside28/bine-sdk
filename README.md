<p align="left">
  <a href="https://discord.gg/hgdauHFrM">
    <img src="https://img.shields.io/badge/Discord-Join%20the%20Server-5865F2?style=for-the-badge&logo=discord&logoColor=white" alt="Join our Discord" height="36" />
  </a>
</p>

# `bine-sdk` — Public C99 ABI, Frontend & Mod SDK (`0BSD`)

> **Russian version:** [README.ru.md](README.ru.md)

`bine-sdk` is the permissive (`0BSD`) public interface repository for the `bine` ecosystem. It has **zero dependencies** on `bine` or `bine-ps4` and defines the stable C99 ABI boundary between the core engine, platform frontends, developer modules, and mods.

## Contents

- **Public C99 ABI Headers (`include/bine/` — all 10 headers):**
  - `base.h` — C99 ABI foundation macros (`BINE_PTR_FIELD`, `BINE_API_EXPORT`, `BINE_STATIC_ASSERT`), `BineLogSink`, and `BineEnvOps`
  - `sdk.h` — umbrella include (`base.h`, `mod_api.h`, `dev_inspector.h`, `dev_module.h`, `frontend.h`, `shader_frontend_abi.h`)
  - `mod_api.h` — Mod API versioning (`BINE_MOD_API_VERSION`, `BineModApiVersion`, `BineModApiInfo`)
  - `dev_inspector.h` — Frame Debugger / inspector draw semantic queries & live shader injection params (`BineDrawSemanticInfo`, `BineQueryDrawSemantics`)
  - `dev_module.h` — Cross-platform external HLE / developer module contract (`BineDevModuleEntry`, `BineDevHostApi`, `BB_DEV_MODULES`)
  - `frontend.h` — Platform frontend module C99 ABI contract (`BineFrontendGetModule`, `BineFrontendModule`, `BineGuestMemoryOps`, `BineCoreApi`; see [docs/FRONTEND_ABI.md](docs/FRONTEND_ABI.md))
  - `shader_frontend_abi.h` — External shader frontend ABI (`BineShaderRegisterModel`, `BineShaderFrontendVtable`, `BineShaderCoreApi`, `BineSpirvBuilderOps`; see [docs/SHADER_FRONTEND_ABI.md](docs/SHADER_FRONTEND_ABI.md))
  - `frame_plugin.h` — Unified C99 Frame Plugin ABI (`BineFramePluginGetVtable`, Upscaler / RT Denoiser / Frame Gen, optional `query_required_vk_extensions`; see [docs/FRAME_PIPELINE_AND_PLUGIN_API.md](docs/FRAME_PIPELINE_AND_PLUGIN_API.md)). Load external plugins via `BINE_FRAME_PIPELINE_PLUGIN=/path/to/plugin.so` or profile key `plugin=/path/to/plugin.so`.
  - `upscaler_backend_abi.h` — External upscaler backend bridge (`bine_upscaler_backend_v1_t`, 64-bit `frame_index_u64`)
  - `frame_pipeline_sdk.h` — *Legacy/deprecated* v1 frame contract compatibility header (`bine_frame_plugin_get_v1`)
- **Build & Packaging (`CMakeLists.txt`, `bine-sdk.pc.in`, `tools/bine-mod-pack.py`):** CMake `bine::sdk` target, `pkg-config` (`bine-sdk.pc`), C99/C++20 CTest ABI suite, and standalone Ed25519 mod signing/packaging CLI (`keygen`, `sign`, `verify`, `pack`).
- **Null Frontend Example ([`examples/frontend_null/`](examples/frontend_null/)):** Real C99 platform frontend example implementing `BineFrontendGetModule`, `BineGuestMemoryOps`, and `BineGameHints` using only `include/bine/frontend.h`.
- **Non-GCN Shader Frontend Example ([`examples/shader_frontend_minimal/`](examples/shader_frontend_minimal/)):** Minimal C99 non-GCN shader frontend implementing `BineShaderFrontendGetVtable`, a Wave32 register model without `EXEC`, radian `FSin`/`FCos`, and explicit `BINE_SHADER_ATOMIC_ADD` using only `include/bine/shader_frontend_abi.h`.
- **Minimal Dev-Module Example ([`examples/frontend_minimal/`](examples/frontend_minimal/)):** Legacy PS4 dev-module / HLE stub skeleton demonstrating `sdk.h`, `mod_api.h`, `dev_inspector.h`, and `dev_module.h` (`BINE_DECLARE_MODULE`) without `#include`-ing internal `bine` C++ headers.
- **Passthrough Upscaler Plugin Example ([`examples/plugin_upscaler_passthrough/`](examples/plugin_upscaler_passthrough/)):** Minimal C99 frame plugin implementing `BineFramePluginGetVtable` from `include/bine/frame_plugin.h`.
- **Mod Examples & Docs ([`examples/mods/`](examples/mods/), [`docs/MODDING.md`](docs/MODDING.md), [`docs/DEV_SDK.md`](docs/DEV_SDK.md)):** Reference examples for texture replacement, shader DSL injections (`*.inject.glsl`), custom post-processing passes, Lua hooks, and Ed25519-signed mod packages.

## License

`bine-sdk` is licensed under the **Zero-Clause BSD (`0BSD`)** license — see [LICENSE](LICENSE). Any open-source or proprietary frontend, plugin, or mod may include and use these headers with no copyleft obligations.

## Contributors

| Contributor | Role |
|---|---|
| [@deadinside28](https://github.com/deadinside28) | Project author & maintainer |
| [@claude](https://github.com/claude) (`Claude Opus 5.5 / Sonnet 5.5`) | ABI design & review |
| [Gemini 4](https://github.com/apps/gemini-code-assist) (`gemini-code-assist[bot]`) | SDK examples, verification & documentation |
| [DeepSeek](https://github.com/deepseek-ai) / [OpenAI Codex](https://github.com/apps/chatgpt-codex-connector) | Implementation & test tooling |

See [AUTHORS.md](AUTHORS.md) for details.

## Community

- **Discord:** https://discord.gg/hgdauHFrM

## Support the Project

- **Boosty:** https://boosty.to/deadinside_28/donate
- **Lava.top:** https://app.lava.top/1588995932?tabId=donate
- **Tribute (Telegram):** https://web.tribute.tg/d/U8u
