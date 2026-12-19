#!/usr/bin/env python3
"""Run two identical-binary pairs per path, then both comparison orders."""
import csv
import hashlib
import math
from pathlib import Path
import statistics
import subprocess
import sys


def measure():
    base, candidate, output = map(Path, sys.argv[1:])
    output.mkdir(parents=True, exist_ok=False)
    for binary in (base, candidate):
        print(binary, hashlib.sha256(binary.read_bytes()).hexdigest())
    variants = {"base": (base, 0, 64), "plain": (candidate, 0, 64),
                "configured": (candidate, 1, 64), "wide": (candidate, 1, 128)}
    controls = [v for v in variants for _ in range(4)]
    sequence = controls + list(variants) + list(reversed(variants))
    with (output / "samples.csv").open("w", newline="") as f:
        writer = csv.writer(f)
        writer.writerow(("order", "pass", "variant", "index", "ns"))
        for order in range(4):
            samples = {v: [] for v in variants}
            for run, name in enumerate(sequence):
                binary, flag, count = variants[name]
                raw = subprocess.check_output([binary, str(flag), str(order), str(count)])
                ns = sorted(map(int, raw.splitlines()))
                assert len(ns) == 1000 and min(ns) > 0
                writer.writerows((order, run, name, i, int(value))
                                 for i, value in enumerate(raw.splitlines()))
                samples[name].append([ns[0], statistics.median(ns), ns[math.ceil(.95*len(ns))-1]])
            for metric, column in enumerate(("min", "median", "p95")):
                values = {k: [row[metric] for row in group] for k, group in samples.items()}
                def gap(x, y):
                    return 100*(y/x-1)
                floor = {k: max(abs(gap(a,b)), abs(gap(c,d)))
                         for k, (a,b,c,d,_,_) in values.items()}
                for name in variants:
                    ref = values["base"]
                    v = values[name]
                    print(order, column, name, *v[-2:], "floor", round(floor[name], 2),
                          "delta", *([round(gap(ref[i],v[i]), 2) for i in (-2,-1)]
                                     if name != "wide" else ["-"]))


if __name__ == "__main__":
    measure()
