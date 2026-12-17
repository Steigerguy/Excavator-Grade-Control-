#!/usr/bin/env python3
"""Compare a KiCad netlist exported from the schematic with design.py."""
import os, re, sys
sys.path.insert(0, os.path.dirname(__file__))
from design import nets
s = open(sys.argv[1]).read()
got = {}
for m in re.finditer(r'\(net \(code "?\d+"?\) \(name "([^"]*)"\)(.*?)\)\s*(?=\(net |\)\s*\)\s*$)', s, re.S):
    name = m.group(1).lstrip("/")
    nodes = set(re.findall(r'\(node \(ref "([^"]+)"\) \(pin "([^"]+)"\)', m.group(2)))
    nodes = {n for n in nodes if not n[0].startswith("#")}
    if name.startswith("unconnected-") or name.startswith("Net-("):
        if len(nodes) > 1:
            got.setdefault("?" + name, set()).update(nodes)
        continue
    got[name] = nodes
want = {k: set(v) for k, v in nets().items()}
bad = 0
for n in sorted(set(want) | set(got)):
    if want.get(n) != got.get(n):
        bad += 1
        print("MISMATCH", n, "want-only", sorted(want.get(n, set()) - got.get(n, set())),
              "sch-only", sorted(got.get(n, set()) - want.get(n, set())))
print("nets checked:", len(want), "mismatches:", bad)
sys.exit(1 if bad else 0)
