# Minimal `bine-sdk` Frontend / Module Example

A self-contained C99 example using **only** the public `include/bine/` headers (`<bine/sdk.h>`), with zero internal `bine` or `bine-ps4` dependencies.

## Build & Run (Standalone Smoke Test)

```sh
make
./frontend_minimal
```

This builds `frontend_minimal` with `-DBINE_SDK_STANDALONE` (a tiny host-stub harness so the example links and runs without `bb-probe`), exercises module/export registration, `BineQueryDrawSemantics`, `BineFormatDrawBadges`, and `BineInjectSetParam`, and exits with `0`.

## Build as a Loadable Module (`BB_DEV_MODULES`)

```sh
make plugin
BB_DEV_MODULES=./libminimal_frontend.so /path/to/bb-probe ...
```
