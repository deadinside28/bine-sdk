# Mods — documentation index

The mods documentation now lives in **[`docs/mods/`](mods/README.md)**, split by feature. This
page is kept as the entry point for links from the code and older notes.

Start with [docs/mods/README.md](mods/README.md): it has the five-minute quick start, the list of
capabilities and the ready examples in [`examples/mods/`](../examples/mods/).

## Where to read what

| Topic | Page |
|---|---|
| What a mod is, quick start, examples | [mods/README.md](mods/README.md) |
| `mod.toml` keys, `enabled.toml`, conflicts, API versioning | [mods/manifest.md](mods/manifest.md) |
| File replacement, archives, HKS functions | [mods/files.md](mods/files.md) |
| Texture replacement and texture dumping | [mods/textures.md](mods/textures.md) |
| Vertex shader injections | [mods/injections.md](mods/injections.md) |
| Full-screen post-processing passes | [mods/passes.md](mods/passes.md) |
| Lua hooks and the Lua API | [mods/lua.md](mods/lua.md) |
| Game knowledge profiles (`profiles/<TITLE_ID>.toml`) | [mods/profiles.md](mods/profiles.md) |
| Adding a game profile | [mods/adding-a-game-profile.md](mods/adding-a-game-profile.md) |
| Packages (`mod-install.sh`) and `mod.sig` | [mods/packages.md](mods/packages.md) |
| bine-sdk: HLE module macros, draw semantics, frame debugger, collect-logs | [DEV_SDK.md](DEV_SDK.md) |
| Frame debugger (F8) | [mods/frame-debugger.md](mods/frame-debugger.md) |
| FAQ | [mods/faq.md](mods/faq.md) |
| Every `BB_*` variable | [ENVIRONMENT.md](https://github.com/deadinside28/bine/blob/main/docs/ENVIRONMENT.md) |

## Section names used by code comments

Older code comments point at sections of this file. They map like this:

| Old section | Now |
|---|---|
| "Where mods live", "mod.toml", "enabled.toml", "Conflicts", "Starting the game" | [Manifest](mods/manifest.md) |
| "Files inside archives", "Script functions (HKS)" | [Files and archives](mods/files.md) |
| "Mod packages", "`mod.sig` format", "API versioning" | [Packages](mods/packages.md) and [Manifest](mods/manifest.md#api-versioning) |
| "Shader injections" | [Injections](mods/injections.md) |
| "Game profiles", "Adding a profile (PR)" | [Profiles](mods/profiles.md), [Adding a game profile](mods/adding-a-game-profile.md) |
| "Post-processing passes (mods SDK)" | [Passes](mods/passes.md) |
| "Lua hooks (mods SDK)" | [Lua hooks](mods/lua.md) |

## Two rules that are easy to get wrong

- `enabled.toml` keys are **folder names**. A package installed by `tools/mod-install.sh` is
  `mods/<id>/`, so its key is the package `id`; a folder copied by hand uses the folder name.
  The manifest `name` is display-only.
- The mods API is version 2 (a manifest without `api` means version 1). A newer build supports old
  mods; a mod that asks for a newer API is skipped with a readable log line and the game starts.

The old launcher-only loose mods (folders without `mod.toml`) still work and are described in
[MODS.md](https://github.com/deadinside28/bine/blob/main/docs/MODS.md). The runtime applies manifest mods after the launcher's merge.
