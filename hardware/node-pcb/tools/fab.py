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
from design import PARTS, JLC_MPN  # noqa: E402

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
    rows = list(csv.DictReader(open(raw)))
    os.remove(raw)
    # DNP parts carry "exclude from position files", so kicad-cli skips them; add them from the
    # board in the same convention (X, -Y, footprint rotation) for the gyro variant.
    have = {r["Ref"] for r in rows}
    import pcbnew  # noqa: E402  (KiCad's python)
    for fp in pcbnew.LoadBoard(PCB).GetFootprints():
        ref = fp.GetReference()
        if ref in have or ref.startswith("H"):
            continue
        pos = fp.GetPosition()
        rows.append({"Ref": ref, "PosX": f"{pcbnew.ToMM(pos.x):.6f}", "PosY": f"{-pcbnew.ToMM(pos.y):.6f}",
                     "Rot": f"{fp.GetOrientationDegrees():.6f}"})

    def refkey(r):
        m = re.match(r"([A-Z]+)(\d+)", r)
        return (m.group(1), int(m.group(2)))

    def placed(p, gyro):
        # machine-placed: has an LCSC field (wire pads / jumper / holes don't), and not DNP
        # unless this is the gyro-on-every-board variant
        return bool(p.get("lcsc")) and not p["ref"].startswith("H") and (gyro or not p.get("dnp"))

    def groups_of(sel):
        groups = {}
        for p in PARTS:
            if p["ref"].startswith("H"):
                continue
            fit = sel(p)
            key = (p["value"], p["fp"].split(":")[1], p.get("lcsc", ""), fit)
            g = groups.setdefault(key, {"refs": [], "notes": []})
            g["refs"].append(p["ref"])
            if p.get("mpn") and p["mpn"] not in g["notes"]:
                g["notes"].append(p["mpn"])
        return sorted(groups.items(), key=lambda kv: min(map(refkey, kv[1]["refs"])))

    # Assembly files (JLCPCB format): BOM and CPL hold the same machine-placed set.
    #   GradeNode-BOM/CPL.csv       gyro (U5, C14) not fitted - fit it on the cab board yourself
    #   GradeNode-BOM/CPL-gyro.csv  gyro fitted on every board (unused on the non-cab boards)
    # JLC's part models don't all share KiCad's zero rotation / origin. Corrections found
    # from JLC's assembly preview (pink dot = JLC pin 1 must sit on the silk pin-1 triangle):
    #   (dx mm, dy mm in board coords, extra rotation deg, counter-clockwise)
    JLC_FIX = {
        "U1": (0.0, 0.0, 180.0),   # TSOT-23-6: JLC model is 180 deg from KiCad
        "D5": (0.0, 0.0, 180.0),   # SOT-23: same
        "U6": (0.0, 0.0, 180.0),   # SOT-23-6: same family, assumed same - check in the preview
        "U3": (0.0, 0.0, -90.0),   # SOIC-8: JLC model is 90 deg from KiCad
        "U2": (-2.7, 0.0, 0.0),    # ESP32-C3-MINI-1: JLC centres on the pads, not the body
    }

    def jlc(r):
        dx, dy, dr = JLC_FIX.get(r["Ref"], (0.0, 0.0, 0.0))
        x = float(r["PosX"]) + dx
        y = float(r["PosY"]) - dy
        rot = (float(r["Rot"]) + dr) % 360.0
        return f"{x:.6f}mm", f"{y:.6f}mm", f"{rot:.6f}"

    for suffix, gyro in (("", False), ("-gyro", True)):
        refs_placed = {p["ref"] for p in PARTS if placed(p, gyro)}
        with open(os.path.join(FAB, f"GradeNode-CPL{suffix}.csv"), "w", newline="") as f:
            w = csv.writer(f)
            w.writerow(["Designator", "Mid X", "Mid Y", "Layer", "Rotation"])
            for r in rows:
                if r["Ref"] in refs_placed:
                    x, y, rot = jlc(r)
                    w.writerow([r["Ref"], x, y, "Top", rot])
        with open(os.path.join(FAB, f"GradeNode-BOM{suffix}.csv"), "w", newline="") as f:
            w = csv.writer(f)
            w.writerow(["Comment", "Designator", "Footprint", "LCSC Part #"])
            for (val, fp, lcsc, fit), g in groups_of(lambda p: placed(p, gyro)):
                if fit:
                    refs = sorted(g["refs"], key=refkey)
                    mpn = next((JLC_MPN[r] for r in refs if r in JLC_MPN), val)
                    w.writerow([mpn, ",".join(refs), fp, "" if lcsc == "verify" else lcsc])

    # Full BOM with notes, the not-fitted parts and the cab-only gyro.
    def fit_text(p):
        return "DNP (cab node only)" if p.get("dnp") else ("yes" if p.get("lcsc") else "no - hand/none")
    with open(os.path.join(FAB, "GradeNode-BOM-full.csv"), "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["Comment", "Designator", "Footprint", "Qty", "MPN / notes", "LCSC", "Fit"])
        for (val, fp, lcsc, fit), g in groups_of(fit_text):
            refs = sorted(g["refs"], key=refkey)
            w.writerow([val, ",".join(refs), fp, len(refs), "; ".join(g["notes"]), lcsc, fit])

    run("kicad-cli", "sch", "export", "pdf", "-o", os.path.join(FAB, "GradeNode-schematic.pdf"), SCH)
    print("fab outputs in", FAB)


if __name__ == "__main__":
    main()
