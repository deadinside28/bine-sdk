#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 bine contributors
# SPDX-License-Identifier: 0BSD
"""Summarize bb-probe --shader-stats CSVs (docs/SHADER_ABI_V2.ru.md step 0).

One row per pipeline and stage; the same stage permutation can appear in several pipelines.
The tables count each (program, permutation, stage) once: the code the driver compiled, not how
often a pipeline uses it. Statistics are static (instructions, registers, scratch, occupancy), not
a GPU-time measurement.

Usage:
    python3 tools/shader_stats_summary.py BASE.csv OPT.csv [--label NAME] [--opt-log LOG]
"""
import argparse
import csv
import re
import statistics
import sys
from collections import defaultdict

HEAVY_INFAMOUS = ("ce1675e0", "64ad2129", "5b1e2375")
FIELDS = ("instructions", "vgprs", "sgprs", "scratch", "lds", "spilled_vgprs",
          "spilled_sgprs", "subgroups_per_simd", "code_size")


def load(path):
    rows = {}
    with open(path, newline="") as f:
        for row in csv.DictReader(f):
            if row.get("status") != "ok":
                continue
            key = (row.get("pipeline", ""), row["program"], row["permutation"], row["stage"])
            rows[key] = row
    return rows


def as_int(row, field):
    try:
        return int(row[field])
    except (KeyError, ValueError):
        return 0


def join(base, opt):
    keys = sorted(set(base) & set(opt))
    # The same module can be used by pipelines with different fixed state (vertex input, blend,
    # ...), and ACO's code differs. Keep one pair per module: the pipeline that compiles the most
    # instructions before -O, so the table is per module and not per use.
    by_module = {}
    skipped_modules = set()
    for key in keys:
        b, o = base[key], opt[key]
        module = (b["program"], b["permutation"], b["stage"])
        if o.get("module_opt", "1") != "1":
            skipped_modules.add(module)
            continue
        if module not in by_module or as_int(b, "instructions") > as_int(
                by_module[module][0], "instructions"):
            by_module[module] = (b, o)
    pairs = list(by_module.values())
    missing = len(set(base) ^ set(opt))
    return pairs, missing, len(skipped_modules)


def values(pairs, side, field):
    return [as_int(pair[side], field) for pair in pairs]


def fmt_delta(base, opt):
    if base == 0:
        return "—"
    return f"{(opt - base) * 100.0 / base:+.1f}%"


def summary_table(pairs, label):
    print(f"\n### {label}: модулей (program, permutation, stage) — {len(pairs)}\n")
    print("| поле | как есть, медиана | после -O, медиана | Δ медиан | как есть, сумма | после -O, сумма | Δ суммы |")
    print("|---|---:|---:|---:|---:|---:|---:|")
    for field in FIELDS:
        b = values(pairs, 0, field)
        o = values(pairs, 1, field)
        if not b:
            continue
        mb, mo = statistics.median(b), statistics.median(o)
        sb, so = sum(b), sum(o)
        print(f"| {field} | {mb:g} | {mo:g} | {fmt_delta(mb, mo)} | {sb} | {so} | {fmt_delta(sb, so)} |")
    improved = sum(1 for b, o in pairs
                   if as_int(o, "instructions") < as_int(b, "instructions"))
    worse = sum(1 for b, o in pairs
                if as_int(o, "instructions") > as_int(b, "instructions"))
    same = len(pairs) - improved - worse
    print(f"| instructions, число модулей | лучше: {improved} | хуже: {worse} | без изменений: {same} | | | |")


def stage_table(pairs):
    by_stage = defaultdict(list)
    for b, o in pairs:
        by_stage[b["stage"]].append((b, o))
    print("\n### По стадиям\n")
    print("| стадия | модулей | инструкции, медиана | после -O | Δ | VGPR, медиана | после -O | Δ |")
    print("|---|---:|---:|---:|---:|---:|---:|---:|")
    for stage in sorted(by_stage):
        rows = by_stage[stage]
        b = values(rows, 0, "instructions")
        o = values(rows, 1, "instructions")
        bv = values(rows, 0, "vgprs")
        ov = values(rows, 1, "vgprs")
        print(f"| {stage} | {len(rows)} | {statistics.median(b):g} | {statistics.median(o):g} | "
              f"{fmt_delta(statistics.median(b), statistics.median(o))} | "
              f"{statistics.median(bv):g} | {statistics.median(ov):g} | "
              f"{fmt_delta(statistics.median(bv), statistics.median(ov))} |")


def gcn_ratios(pairs):
    rows = []
    for b, o in pairs:
        gcn_instr = as_int(b, "gcn_instructions")
        gcn_vgpr = as_int(b, "gcn_vgprs")
        if gcn_instr <= 0:
            continue
        aco_instr = as_int(b, "instructions")
        aco_vgpr = as_int(b, "vgprs")
        rows.append((b, o, aco_instr / gcn_instr,
                     aco_vgpr / gcn_vgpr if gcn_vgpr > 0 else None))
    return rows


def ratio_table(pairs):
    rows = gcn_ratios(pairs)
    print("\n### ACO / исходный GCN\n")
    if not rows:
        print("В CSV нет gcn_instructions: прогон был без .in или старой версией инструмента.")
        return
    instr = [r[2] for r in rows]
    vgpr = [r[3] for r in rows if r[3] is not None]
    print(f"Модулей с исходным GCN: {len(rows)}. "
          f"Инструкции ACO/GCN: медиана {statistics.median(instr):.2f}, "
          f"максимум {max(instr):.2f}. "
          f"VGPR ACO/GCN: медиана {statistics.median(vgpr):.2f}, максимум {max(vgpr):.2f}.")
    print("\n| # | игра/модуль | стадия | ACO instr | GCN instr | ACO/GCN | ACO VGPR | GCN VGPR | VGPR ratio |")
    print("|---:|---|---|---:|---:|---:|---:|---:|---:|")
    worst = sorted(rows, key=lambda r: r[2], reverse=True)[:20]
    for i, (b, o, ratio, vratio) in enumerate(worst, 1):
        print(f"| {i} | {b['program']} | {b['stage']} | {as_int(b, 'instructions')} | "
              f"{as_int(b, 'gcn_instructions')} | {ratio:.2f}× | {as_int(b, 'vgprs')} | "
              f"{as_int(b, 'gcn_vgprs')} | "
              f"{'—' if vratio is None else f'{vratio:.2f}×'} |")


def top_gains(pairs, limit=20):
    gains = []
    for b, o in pairs:
        bi, oi = as_int(b, "instructions"), as_int(o, "instructions")
        if bi:
            gains.append((bi - oi, b["program"], b["permutation"], b["stage"], bi, oi,
                          as_int(b, "vgprs"), as_int(o, "vgprs")))
    gains.sort(reverse=True)
    print(f"\n### Топ-{limit} по выигрышу инструкций\n")
    print("| # | программа | перестановка | стадия | было | стало | выигрыш | Δ | VGPR было/стало |")
    print("|---:|---|---|---|---:|---:|---:|---:|---:|")
    for i, (gain, program, permutation, stage, bi, oi, bv, ov) in enumerate(gains[:limit], 1):
        print(f"| {i} | {program} | {permutation} | {stage} | {bi} | {oi} | {gain} | "
              f"{fmt_delta(bi, oi)} | {bv}/{ov} |")


def heavy(pairs):
    print("\n### Известные тяжёлые шейдеры inFAMOUS\n")
    print("| программа | перестановка | стадия | GCN instr | ACO instr | ACO/GCN | GCN VGPR | ACO VGPR | VGPR ratio |")
    print("|---|---|---|---:|---:|---:|---:|---:|---:|")
    found = False
    for b, o in pairs:
        if any(b["program"].lower().endswith(h) for h in HEAVY_INFAMOUS):
            found = True
            bi, oi = as_int(b, "instructions"), as_int(o, "instructions")
            gi, gv = as_int(b, "gcn_instructions"), as_int(b, "gcn_vgprs")
            print(f"| {b['program']} | {b['permutation']} | {b['stage']} | {gi} | {bi} | "
                  f"{'—' if gi <= 0 else f'{bi / gi:.2f}×'} | {gv} | {as_int(b, 'vgprs')} | "
                  f"{'—' if gv <= 0 else f'{as_int(b, 'vgprs') / gv:.2f}×'} |")
    if not found:
        print("| — | — | — | — | — | — | — | — | — |")


def opt_time(path):
    if not path:
        return
    text = open(path, encoding="utf-8", errors="replace").read()
    match = re.search(r"SPIRV-Tools (\d+) optimized, (\d+) failed, (\d+) invalid, "
                      r"([\d.]+) ms total, ([\d.]+) ms/module", text)
    if match:
        print(f"\nspirv-opt: оптимизировано {match.group(1)}, ошибок {match.group(2)}, "
              f"невалидных {match.group(3)}, всего {match.group(4)} мс, "
              f"{match.group(5)} мс/модуль (включая spirv-val входа и выхода).")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("base")
    parser.add_argument("opt")
    parser.add_argument("--label", default="игра")
    parser.add_argument("--opt-log")
    args = parser.parse_args()
    base, opt = load(args.base), load(args.opt)
    pairs, missing, skipped = join(base, opt)
    if not pairs:
        print("Нет общих оптимизированных строк: проверь, что это CSV одного кэша и один прогон "
              "с/без BB_SHADER_OPT=1.", file=sys.stderr)
        return 1
    print(f"# {args.label}: как есть против spirv-opt -O\n")
    print(f"Строк как есть: {len(base)}, после -O: {len(opt)}, общих модулей: {len(pairs)}, "
          f"несовпавших: {missing}, не оптимизировано (исключено): {skipped}.")
    summary_table(pairs, args.label)
    stage_table(pairs)
    ratio_table(pairs)
    top_gains(pairs)
    heavy(pairs)
    opt_time(args.opt_log)
    return 0


if __name__ == "__main__":
    sys.exit(main())
