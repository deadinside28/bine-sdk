#!/usr/bin/env bash
# SPDX-FileCopyrightText: Copyright 2026 bine contributors
# SPDX-License-Identifier: 0BSD
# pgo_collect.sh CMD...: one run against a BB_PGO=generate build; verifies that the profile grew.
# Run it from the repository whose build is instrumented. The instrumented code dumps its counters
# periodically, so give the run enough time (a game run: 90-120 s). Builds are not done here.
#   BINE_BUILD_DIR  CMake build directory (default: out/build)
#   BINE_PGO_DIR    profile directory (default: pgo)
set -euo pipefail
build_dir=${BINE_BUILD_DIR:-out/build}
pgo_dir=${BINE_PGO_DIR:-pgo}
if (( $# == 0 )); then
    echo 'usage: tools/pgo_collect.sh CMD...' >&2
    exit 2
fi
grep -q '^BB_PGO:STRING=generate' "$build_dir/CMakeCache.txt" 2>/dev/null || {
    echo "pgo_collect: $build_dir is not a BB_PGO=generate build" >&2; exit 2; }
count() { find "$pgo_dir" -name '*.gcda' 2>/dev/null | wc -l; }
before=$(count)
echo "pgo_collect: profile before: $before .gcda files"
"$@"
after=$(count)
if (( after <= before )); then
    echo "pgo_collect: no new .gcda (before $before, after $after); was the run long enough?" >&2
    exit 1
fi
bytes=$(du -sb "$pgo_dir" | cut -f1)
printf 'pgo_collect: profile after: %s files (+%s), %s bytes\n' "$after" "$((after - before))" "$bytes"
echo 'pgo_collect: rebuild with BB_LTO=ON BB_PGO=use'
