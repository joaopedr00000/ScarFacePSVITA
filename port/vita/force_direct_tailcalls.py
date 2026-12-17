#!/usr/bin/env python3
"""Convert only direct lifted jumps in existing private generated partitions.
Never upload the input or output game sources. Compile with Clang -O1 ARMv7.
"""
import argparse
import pathlib
import re

p = argparse.ArgumentParser()
p.add_argument("--generated", required=True, type=pathlib.Path)
p.add_argument("--out", required=True, type=pathlib.Path)
p.add_argument("--partitions", nargs="+", type=int, default=[6, 7])
a = p.parse_args()
if a.generated.resolve() == a.out.resolve():
    p.error("use a separate output directory")
a.out.mkdir(parents=True, exist_ok=True)
pattern = re.compile(r"X86_SAVE_FLAGS\(\); (sub_[0-9A-Fa-f]+)\(ctx, base\); return;")
for i in a.partitions:
    if not 0 <= i < 64:
        p.error("partition outside 0..63")
    name = f"x86_recomp.{i}.cpp"
    s = (a.generated / name).read_text()
    s, n = pattern.subn(r"X86_SAVE_FLAGS(); [[clang::musttail]] return \1(ctx, base);", s)
    (a.out / name).write_text(s)
    print(f"partition {i}: {n} direct jumps converted")
