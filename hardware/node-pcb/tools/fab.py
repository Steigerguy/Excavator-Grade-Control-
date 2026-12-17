#!/usr/bin/env python3
"""Make fabrication outputs in fab/: gerbers + drill zip, JLC-style BOM and CPL,
schematic PDF. Needs kicad-cli (KiCad 7)."""
import csv
import os
import re
import subprocess
import sys
import zipfile

sys.path.insert(0, os.path.dirname(__file__))
from design import PARTS  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
PRJ = os.path.normpath(os.path.join(HERE, ".."))
FAB = os.path.join(PRJ, "fab")
PCB = os.path.join(PRJ, "GradeNode.kicad_pcb")
SCH = os.path.join(PRJ, "GradeNode.kicad_sch")
LAYERS = "F.Cu,B.Cu,F.Paste,B.Paste,F.SilkS,B.SilkS,F.Mask,B.Mask,Edge.Cuts"


def run(*args):
    subprocess.run(args, check=True, stdout=subprocess.DEVNULL)


def main():
    gdir = os.path.join(FAB, "gerbers")
    os.makedirs(gdir, exist_ok=True)
    for f in os.listdir(gdir):
        os.remove(os.path.join(gdir, f))
    run("kicad-cli", "pcb", "export", "gerbers", "-l", LAYERS, "--subtract-soldermask", "-o", gdir + "/", PCB)
    run("kicad-cli", "pcb", "export", "drill", "--format", "excellon", "--excellon-separate-th",
        "--generate-map", "--map-format", "gerberx2", "-o", gdir + "/", PCB)
    with zipfile.ZipFile(os.path.join(FAB, "GradeNode-gerbers.zip"), "w", zipfile.ZIP_DEFLATED) as z:
        for f in sorted(os.listdir(gdir)):
            z.write(os.path.join(gdir, f), f)

    # placement (CPL) in JLC column names
    raw = os.path.join(FAB, "pos-raw.csv")
    run("kicad-cli", "pcb", "export", "pos", "--format", "csv", "--units", "mm", "--side", "front",
        "-o", raw, PCB)
    # not machine-placed: DNP parts, mounting holes, wire pads / solder jumper (no LCSC field)
    dnp = {p["ref"] for p in PARTS if p.get("dnp") or not p.get("lcsc")}
    rows = list(csv.DictReader(open(raw)))
    with open(os.path.join(FAB, "GradeNode-CPL.csv"), "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["Designator", "Mid X", "Mid Y", "Layer", "Rotation"])
        for r in rows:
            if r["Ref"] in dnp or r["Ref"].startswith("H"):
                continue
            w.writerow([r["Ref"], r["PosX"] + "mm", r["PosY"] + "mm", "Top", r["Rot"]])
    os.remove(raw)

    # BOM grouped by value + footprint
    groups = {}
    for p in PARTS:
        if p["ref"].startswith("H"):
            continue
        fit = "DNP (cab node only)" if p.get("dnp") else ("yes" if p.get("lcsc") else "no - hand/none")
        key = (p["value"], p["fp"].split(":")[1], p.get("lcsc", ""), fit)
        g = groups.setdefault(key, {"refs": [], "notes": []})
        g["refs"].append(p["ref"])
        if p.get("mpn") and p["mpn"] not in g["notes"]:
            g["notes"].append(p["mpn"])

    def refkey(r):
        m = re.match(r"([A-Z]+)(\d+)", r)
        return (m.group(1), int(m.group(2)))

    ordered = sorted(groups.items(), key=lambda kv: min(map(refkey, kv[1]["refs"])))
    # Assembly BOM (JLCPCB format): only the parts the machine places, same set as the CPL.
    with open(os.path.join(FAB, "GradeNode-BOM.csv"), "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["Comment", "Designator", "Footprint", "LCSC Part #"])
        for (val, fp, lcsc, fit), g in ordered:
            if fit != "yes":
                continue
            refs = sorted(g["refs"], key=refkey)
            w.writerow([val, ",".join(refs), fp, "" if lcsc == "verify" else lcsc])

    # Full BOM with notes, the not-fitted parts and the cab-only gyro.
    with open(os.path.join(FAB, "GradeNode-BOM-full.csv"), "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["Comment", "Designator", "Footprint", "Qty", "MPN / notes", "LCSC", "Fit"])
        for (val, fp, lcsc, fit), g in ordered:
            refs = sorted(g["refs"], key=refkey)
            w.writerow([val, ",".join(refs), fp, len(refs), "; ".join(g["notes"]), lcsc, fit])

    run("kicad-cli", "sch", "export", "pdf", "-o", os.path.join(FAB, "GradeNode-schematic.pdf"), SCH)
    print("fab outputs in", FAB)


if __name__ == "__main__":
    main()
