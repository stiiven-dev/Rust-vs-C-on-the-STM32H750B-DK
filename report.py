#!/usr/bin/env python3
"""Compare the Rust and C benchmark runs.

Usage:
  python3 report.py --rust-log rust.log --c-log c.log \
                    --rust-elf rust/target/thumbv7em-none-eabihf/release/bench-rust \
                    --c-elf c/build/speed/bench.elf

The logs are the terminal output of `cargo run --release` / `make flash` (any extra
lines are ignored; only CONFIG / RESULT lines are read). The ELFs are used for the
size comparison and need arm-none-eabi-size / arm-none-eabi-nm on your PATH
(Rust users can use `cargo size` / `cargo nm` from cargo-binutils instead).
"""
import argparse
import re
import subprocess
import sys


def parse_log(path):
    config, results = {}, {}
    with open(path, errors="replace") as f:
        for line in f:
            m = re.search(r"CONFIG,(.*)", line)
            if m:
                for kv in m.group(1).strip().split(","):
                    k, _, v = kv.partition("=")
                    config[k] = v
            m = re.search(r"RESULT,([\w]+),(\d+),(\d+),(\d+),(\d+),?(\d*)", line)
            if m:
                name, mn, med, mx, chk = m.group(1), *map(int, m.groups()[1:5])
                results[name] = dict(min=mn, med=med, max=mx, check=chk)
    return config, results


def elf_sizes(elf):
    out = subprocess.run(["arm-none-eabi-size", "-A", elf], capture_output=True, text=True, check=True).stdout
    sec = {}
    for line in out.splitlines():
        p = line.split()
        if len(p) == 3 and p[0].startswith(".") and p[1].isdigit() and int(p[2]) != 0:
            sec[p[0]] = int(p[1])
    flash = sum(sec.get(s, 0) for s in (".isr_vector", ".vector_table", ".text", ".rodata", ".data"))
    ram = sum(sec.get(s, 0) for s in (".data", ".bss", ".uninit"))
    return dict(text=sec.get(".text", 0), rodata=sec.get(".rodata", 0), flash=flash, ram=ram)


def kernel_sizes(elf):
    out = subprocess.run(["arm-none-eabi-nm", "-S", elf], capture_output=True, text=True, check=True).stdout
    sizes = {}
    for line in out.splitlines():
        p = line.split()
        if len(p) == 4 and p[3] in ("k_crc32", "k_matmul", "k_sort"):
            sizes[p[3]] = int(p[1], 16)
    return sizes


def ratio(r, c):
    return f"{r / c:5.2f}x" if c else "  n/a"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--rust-log", required=True)
    ap.add_argument("--c-log", required=True)
    ap.add_argument("--rust-elf")
    ap.add_argument("--c-elf")
    a = ap.parse_args()

    rc, rr = parse_log(a.rust_log)
    cc, cr = parse_log(a.c_log)

    print("Setup check (icache/dcache must match the run you intended):")
    print(f"  rust: {rc}\n  c:    {cc}\n")

    print("Correctness: output checksums must match, otherwise the kernels differ.")
    ok = True
    for name in cr:
        if name == "overhead" or name not in rr:
            continue
        same = rr[name]["check"] == cr[name]["check"]
        ok &= same
        print(f"  {name:20s} {'OK' if same else 'MISMATCH'}")
    if not ok:
        print("\n  -> Fix the mismatch before trusting any timing below.\n")

    print("\nCycles, min / median / max (lower is better). ratio = Rust / C:")
    print(f"  {'kernel':20s} {'Rust':>20s} {'C':>20s} {'ratio(min)':>11s} {'ratio(med)':>11s}")
    for name in cr:
        if name not in rr:
            continue
        r, c = rr[name], cr[name]
        print(f"  {name:20s} {r['min']:>6d}/{r['med']:>6d}/{r['max']:>6d} "
              f"{c['min']:>6d}/{c['med']:>6d}/{c['max']:>6d} "
              f"{ratio(r['min'], c['min']):>11s} {ratio(r['med'], c['med']):>11s}")
    print("  (the 'overhead' row is the cost of reading the counter; subtract it from small kernels)")

    if a.rust_elf and a.c_elf:
        rs, cs = elf_sizes(a.rust_elf), elf_sizes(a.c_elf)
        print("\nSize in bytes (includes the start-up code and RTT, which differ a little):")
        print(f"  {'':12s} {'Rust':>8s} {'C':>8s} {'ratio':>8s}")
        for k, label in (("flash", "flash total"), ("text", ".text"), ("rodata", ".rodata"), ("ram", "RAM static")):
            print(f"  {label:12s} {rs[k]:>8d} {cs[k]:>8d} {ratio(rs[k], cs[k]):>8s}")
        rk, ck = kernel_sizes(a.rust_elf), kernel_sizes(a.c_elf)
        print("\nKernel code size alone (fairest size comparison):")
        for k in ("k_crc32", "k_matmul", "k_sort"):
            if k in rk and k in ck:
                print(f"  {k:12s} {rk[k]:>8d} {ck[k]:>8d} {ratio(rk[k], ck[k]):>8s}")


if __name__ == "__main__":
    sys.exit(main())
