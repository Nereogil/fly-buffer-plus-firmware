#!/usr/bin/env python3
"""Diff two FLY buffer captures. Usage: python compare-buffers.py good-<sn>.txt bad-<sn>.txt"""
import sys, os, re, glob

def parse(path):
    meta, vals = {}, {}
    for line in open(path, encoding="utf-8-sig"):
        line = line.strip()
        if line.startswith("#") and ":" in line:
            k, v = line[1:].split(":", 1); meta[k.strip()] = v.strip()
        m = re.match(r"^([A-Za-z_()/^0-9 ]+?)\s*[=:]\s*(.+)$", line)
        if m and not line.startswith(("#", ">>")):
            vals[m.group(1).strip()] = m.group(2).strip()
    return meta, vals

def main():
    args = sys.argv[1:]
    if len(args) != 2:
        found = sorted(glob.glob(os.path.join("captures", "*.txt")))
        print("usage: python compare-buffers.py <fileA> <fileB>")
        print("captures present:"); [print("   ", f) for f in found]
        return 1
    (ma, a), (mb, b) = parse(args[0]), parse(args[1])
    la = ma.get("label", "A"); lb = mb.get("label", "B")
    print(f"A = {la:<10} serial {ma.get('serial','?')}  ({os.path.basename(args[0])})")
    print(f"B = {lb:<10} serial {mb.get('serial','?')}  ({os.path.basename(args[1])})")
    if ma.get("serial") == mb.get("serial"):
        print("\n!! Both captures are from the SAME unit — replug the other buffer.\n")
    keys = sorted(set(a) | set(b))
    w = max(len(k) for k in keys)
    diffs = 0
    print("\n" + "-" * (w + 40))
    for k in keys:
        va, vb = a.get(k, "<absent>"), b.get(k, "<absent>")
        if va == vb:
            print(f"  {k:<{w}}  {va}")
        else:
            diffs += 1
            print(f"* {k:<{w}}  {la}={va}   {lb}={vb}   <-- DIFFERS")
    print("-" * (w + 40))
    print(f"\n{diffs} difference(s).")
    if diffs == 0:
        print("Configs are byte-identical. Software/config is eliminated as the")
        print("difference between the two units — look at hardware, motor, wiring.")
    return 0

sys.exit(main())
