#!/usr/bin/env python3
"""Run KiCad DRC headless (KiCad 7 has no 'kicad-cli pcb drc'). Prints a summary."""
import re, sys, collections
import pcbnew
b = pcbnew.LoadBoard(sys.argv[1])
out = sys.argv[2] if len(sys.argv) > 2 else "/tmp/drc.rpt"
pcbnew.WriteDRCReport(b, out, pcbnew.EDA_UNITS_MILLIMETRES, True)
txt = open(out).read()
c = collections.Counter(re.findall(r'^\[(\w+)\]', txt, re.M))
for k, v in c.most_common():
    if k == 'lib_footprint_issues':
        continue  # footprints are generated/copied in; library table not loaded headless
    print(f"{v:4d} {k}")
m = re.search(r'Found (\d+) unconnected', txt)
print(txt[txt.find('**'):][:0], m.group(0) if m else "")
