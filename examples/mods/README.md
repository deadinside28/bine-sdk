# bine mod examples

Five small, valid mods. Each folder is a package (it has `id`, `name`, `version` and `api`), so
you can install it, copy it into a mods folder, or validate it with the installer.

| Example | Shows | Game |
|---|---|---|
| `01-texture-replace` | a `textures/` file and its key | any game with a matching texture |
| `02-injection-sway` | a vertex sway named by a game profile | Bloodborne (`BB_SHADER_V2=on`) |
| `03-pass-vignette` | a full-screen vignette | any game |
| `04-lua-hook` | a Lua hook by a profile name | Bloodborne |
| `05-package-signed` | a package with `mod.sig` | any game |

Validate all of them:

```sh
for mod in examples/mods/0*; do
    tools/mod-install.sh "$mod" --check || echo "FAILED: $mod"
done
tools/mod-install.sh examples/mods/05-package-signed --check --require-signed
```

Try one in a game without installing anything:

```sh
mkdir -p /tmp/bine-mods
cp -r examples/mods/03-pass-vignette /tmp/bine-mods/vignette
BB_MODS_DIR=/tmp/bine-mods bash run.sh
```

To try several, point `BB_MODS_DIR` at this whole folder. The texture example then warns about
its placeholder key but is otherwise harmless; the injection and Lua examples only apply to
Bloodborne. Start Bloodborne with `BB_SHADER_V2=on` for the injection.

## Notes

- `01-texture-replace` contains `textures/0123456789abcdef_4x4_rgba8_f37.png`. It is a valid
  PNG replacement, but the key is a placeholder: it does not match a real game texture. Dump a
  texture with `BB_TEX_DUMP=1`, edit the dumped DDS, and use its file name instead. The example
  exists to show the folder and the key format.
- `05-package-signed/mod.sig` is signed with an example key. It is not a secret and it proves
  nothing about an author; it shows the format and exercises `--require-signed`. See
  [Packages](https://github.com/deadinside28/bine-ps4/blob/main/docs/mods/packages.md#signature-mod-sig).
- The manifests are package-shaped, but the folders also work as loose mod folders. `name` is
  display-only; `enabled.toml` uses the folder name (or the `id` when the installer creates
  `mods/<id>/`).

The documentation for each feature is in [`docs/mods/`](https://github.com/deadinside28/bine-ps4/blob/main/docs/mods/README.md).

## Test fixtures

The runtime's mod tests use a second set of small mods kept here so that they are readable and
reusable: `example-sdk-lua`, `grass-sway`, `grass-trample`, `post-vignette` (an installable
package with a full-screen pass) and `shader-sway` (an injection named by a program hash). They are
the same files as `tests/mods` in bine-ps4; the tests read that copy, these are for readers.
