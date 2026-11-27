# bine-sdk: the developer SDK

`include/bine/sdk.h` is one include for contributors and mod authors. It pulls in:

| Header | For | What |
|---|---|---|
| `mod_api.h` | mod authors | `BINE_MOD_API_VERSION`, the mods SDK's API version ([MODDING.md](MODDING.md)) |
| `dev_module.h` | port contributors | export PS4 HLE functions (`libSce*` stubs) from a module in a few lines |
| `dev_inspector.h` | both | what the v2 shader translator knows about a draw call |

The headers are C and C++ compatible, ship in the AppImage (`share/bine/include/bine/`) and need
nothing but the compiler: no loader table is edited.

## A new libSce* stub in 20 lines

```c
// libfoo.c   cc -shared -fPIC -Iinclude libfoo.c -o libfoo.so
#include <bine/sdk.h>

BINE_DECLARE_MODULE(libSceFoo, 1)

static BINE_SYSV int64_t foo_init(uint64_t flags, void *out) {
    if (out) *(uint32_t *)out = 1;          // guest memory is host memory
    return 0;                                // SCE_OK
}
BINE_EXPORT_SYSV(libSceFoo, sceFooInit, foo_init)

BINE_STUB_LOG(libSceFoo, sceFooTerm, 0)      // logs each call, returns 0
BINE_STUB_LOG(libSceFoo, sceFooGetState, 1)
```

Start the game with `BB_DEV_MODULES=/path/libfoo.so` (several libraries: `a.so:b.so`). The log
shows `Dev module: libSceFoo::sceFooInit resolved for import ...` for every import it served, and
`Dev stub: libSceFoo::sceFooTerm called (1)` for stubs (the first four calls, then every 1000th).

- `BINE_EXPORT_SYSV(module, symbol, fn)`: `symbol` is the plain function name, a bare identifier.
  The runtime finds it by the name its NID list gives the guest's import. An import whose NID the
  list does not know is exported by the NID string: `BINE_EXPORT_SYSV_NAME(libSceFoo, "bzQExy189ZI", fn)`.
- `BINE_SYSV` is `__attribute__((sysv_abi))`: guest code calls with the System V AMD64 ABI. Declare
  every exported function with it.
- `BINE_STUB_LOG(module, symbol, ret_val)` takes any arguments and returns an integer. A float
  return needs a hand-written function.
- Registered exports are asked before the built-in stubs, so a module can also replace one for
  debugging. A later export of the same symbol replaces the earlier one.
- To keep the code in the tree instead, add the `.c` file to `src/` (`src/runtime*.c` is built
  automatically) and use the same macros.

Finding what to export: run the game, read the `Unresolved import: <NID>#...` lines in the log,
implement a stub for each, repeat.

## Frame debugger and draw semantics

Press **F8** (or the overlay's *Frame debugger* button) and capture a frame. Select a draw: next
to its program hashes the window shows badges taken from the v2 translator's plans (the same
facts the upscaler and the camera tracker use):

| Badge | Meaning |
|---|---|
| `[Scene3D]` `[Skybox]` `[Fullscreen]` `[UI2D]` | the vertex program's role in the frame |
| `[Camera: VP4x4]` `[Camera: V3x4+P4x4]` | where the camera matrix is read from |
| `[Skinned]` `[Instanced]` `[Procedural VS]` | bone palette, per-instance matrix, wind/wave offsets |
| `[AlphaTest]` `[Translucent]` | the pixel program's material class |
| `[SurfaceUV]` | a sampler that only reads material textures (the upscaler gives it a LOD bias) |

Badges need `BB_SHADER_V2=on` (the old translator has no plans: "semantics: unknown").
**Copy VS hash** gives the hash a shader injection or replacement is named by.

The same data is a C call, for tools and dev modules:

```c
BineDrawSemanticInfo info;
if (BineQueryDrawSemantics(vs_hash, ps_hash, &info)) {
    char badges[128];
    BineFormatDrawBadges(&info, badges, sizeof badges);
    printf("%s (%u descriptors)\n", badges, info.num_descriptors);
}
```

`BineDrawSemanticInfo` carries `vs_hash`, `ps_hash`, `vs_role`, `ps_role`, `camera_layout`,
`has_bone_palette`, `has_instance_matrix`, `has_procedural_vertex_offset`, `num_descriptors` and
`surface_uv_sampler_mask`; `cs_hash` is zero (compute is not part of a draw). A pair that was never
created is unknown (`false`). Call it from any thread.

## Bringing up a shader or HLE problem in minutes

1. Reproduce with `BB_SHADER_V2=on`, open F8, capture, click the wrong object (**Pick**), and read
   the badges: a `[Translucent]` draw that disappears points at blending; an `[Instanced]` draw
   with a ghost points at motion history; a `[Skinned]` one at the bone palette.
2. **Hide / Isolate** the draw to confirm it, **Export mod template** to get its hashes and
   textures into a mod folder, and name its shaders in `shaders/<hash>.vs.inject.glsl` to test a
   fix without rebuilding ([injections.md](https://github.com/deadinside28/bine-ps4/blob/main/docs/mods/injections.md)).
3. For a missing system function, write the stub above and iterate with `BB_DEV_MODULES`.
4. Hit **Collect logs** (below) and attach the archive to the issue.

## Collect logs in one click

The overlay's menu (Insert / L3+R3) has **Collect logs** (*Собрать логи*) under *Support*, and the
launcher's Log page has the same button. Both run `tools/collect-logs.sh` and show the archive's
path (`~/bine-support-<time>.tar.gz`). The script is also `bine --collect-logs` / `./bine.sh
--collect-logs`. The archive holds the newest logs, version and commit, hardware and settings;
saves, game files, the user folder and shader caches are left out, home paths become `~` and
common secret keys are redacted. Review it before posting.

## Shader injections: vertex position and live parameters

An injection can read `vertex_pos` (a `vec3`, the model-space position from the first float fetch
attribute) and `mod_params[0..3]` (`params[i]` is the same thing). With them a grass mod bends
blades away from the player:

```glsl
vec3 away = vertex_pos - mod_params[0].xyz;          // (player x, y, z, radius)
float push = clamp(1.0 - length(away) / mod_params[0].w, 0.0, 1.0);
clip.xyz += normalize(away + 0.0001) * push * clip.w * 0.25;
```

The manifest's `[shader_inject] params` give the start values; a dev module feeds the live ones each
frame with `BineInjectSetParam(0, px, py, pz, radius)` (push constants only, no pipeline rebuild;
`BineInjectClearParams()` goes back to the manifest). `vertex_pos` is model space only when the
game's position stream is its first float attribute; check it in the frame debugger (an injection
`clip.x += vertex_pos.x * 0.01;` moves the whole object when it is right).
