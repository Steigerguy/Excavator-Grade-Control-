#!/usr/bin/env python3
"""Generate GradeCab.kicad_pcb from design.py: place, autoroute, pour.

  python3 tools/gen_pcb.py place    -> placed, unrouted board (for review)
  python3 tools/gen_pcb.py route    -> place + freerouting + GND pours

Needs KiCad 7 (pcbnew python), Java and freerouting 1.9 (FREEROUTING_JAR),
plus xvfb-run on a headless machine.
"""
import os
import subprocess
import sys

import pcbnew

sys.path.insert(0, os.path.dirname(__file__))
from design import PARTS, POWER_NETS, HV_NETS  # noqa: E402  (HV = 12 V side: 0.4 mm, 0.2 mm clearance)

HERE = os.path.dirname(os.path.abspath(__file__))
PRJ = os.path.normpath(os.path.join(HERE, ".."))
BOARD = os.path.join(PRJ, "GradeCab.kicad_pcb")
KIFP = "/usr/share/kicad/footprints"
OX, OY = 100.0, 100.0          # board origin (top-left corner) in KiCad mm
W, H = 120.0, 72.0             # board size

# (x, y, rotation_deg) relative to the board's top-left corner. y grows down.
UX, UY = 2.0, 55.4              # Arduino footprint origin = Uno corner (power-header side, USB side)
DX, DY = 76.0, 10.0             # DevKit pin 1 (3V3); antenna end towards the top edge
PLACE = {
    # plug-in modules
    "A1": (UX, UY, 0), "U2": (DX, DY, 0),
    # mounting
    "H1": (3.5, 3.5, 0), "H2": (116.5, 3.5, 0), "H3": (3.5, 68.5, 0), "H4": (116.5, 68.5, 0),
    # screw terminals along the bottom edge (wire entry towards the edge) and GNSS 2 on the right edge
    "J1": (11.0, 65.5, 0), "J2": (23.0, 65.5, 0), "J3": (47.0, 65.5, 0), "J4": (114.5, 60.0, 90),
    # 12 V input path, in the strip between the shield and the terminals
    "F1": (6.5, 54.0, 0), "D2": (22.5, 52.8, 0), "F2": (24.5, 49.5, 0), "D1": (8.0, 50.5, 0),
    # 5 V supply (TSR is 10 mm tall: kept off the shield area), right-hand column
    "C1": (108.5, 20.5, 0), "C2": (112.5, 20.5, 0), "U1": (111.5, 31.0, 90),
    "C3": (108.5, 37.5, 0), "C4": (112.5, 37.5, 0), "R9": (112.0, 40.0, 0), "D4": (108.5, 40.0, 180),
    "D3": (72.6, 50.0, 90),
    # I2C: STEMMA QT on the right edge + 2.54 header
    "J5": (116.6, 14.0, 90), "J6": (107.0, 9.5, 0),
    # CAN (under the shield)
    "U3": (45.0, 42.0, 0), "C9": (45.0, 37.5, 0), "D5": (36.0, 44.0, 0), "R8": (30.0, 44.0, 90),
    # GNSS 1 series resistors (by Arduino D0/D1), GNSS 2 (between the shield and the DevKit)
    "R1": (68.0, 9.0, 0), "R2": (68.0, 11.5, 0), "R3": (72.6, 27.0, 90), "R4": (72.6, 31.0, 90),
    # swing input: series R by the terminal, divider + filter by GPIO34
    "R5": (66.0, 58.0, 0), "R6": (72.6, 13.0, 90), "C10": (72.6, 17.0, 90),
    # shield power jumpers by the Arduino VIN / 3V3 pins
    "JP1": (47.72, 48.6, 0), "JP2": (37.56, 48.6, 0),
}

TEXTS = [  # (text, x, y, size, layer, rotation)
    ("12V IN  +   -", 13.5, 57.6, 1.0, "F.SilkS", 0),
    ("CAN: 12V  GND  H  L", 30.6, 57.6, 1.0, "F.SilkS", 0),
    ("SWING: 5V GND SIG", 52.1, 57.6, 1.0, "F.SilkS", 0),
    ("GNSS2", 106.0, 52.0, 1.0, "F.SilkS", 90), ("5V GND TX RX", 104.0, 52.0, 0.8, "F.SilkS", 90),
    ("BNO085", 112.5, 18.5, 0.8, "F.SilkS", 0),
    ("GradeCab rev A  12V", 60.0, 30.0, 1.5, "B.SilkS", 0),
    ("ESP32-DevKitC + simpleRTK2B + CAN", 60.0, 33.0, 1.0, "B.SilkS", 0),
    ("JP1 5V>VIN, JP2 3V3: leave open unless", 60.0, 36.0, 1.0, "B.SilkS", 0),
    ("the shield needs them", 60.0, 38.0, 1.0, "B.SilkS", 0),
]


def mm(v):
    return pcbnew.FromMM(v)


def pt(x, y):
    return pcbnew.VECTOR2I(mm(OX + x), mm(OY + y))


def fp_lib_path(lib):
    if lib == "GradeCab":
        return os.path.join(PRJ, "lib", "GradeCab.pretty")
    return os.path.join(KIFP, lib + ".pretty")


def outline(board, r=1.5):
    def line(a, b):
        s = pcbnew.PCB_SHAPE(board)
        s.SetShape(pcbnew.SHAPE_T_SEGMENT)
        s.SetStart(pt(*a))
        s.SetEnd(pt(*b))
        s.SetLayer(pcbnew.Edge_Cuts)
        s.SetWidth(mm(0.1))
        board.Add(s)

    def arc(c, start, mid, end):
        s = pcbnew.PCB_SHAPE(board)
        s.SetShape(pcbnew.SHAPE_T_ARC)
        s.SetArcGeometry(pt(*start), pt(*mid), pt(*end))
        s.SetLayer(pcbnew.Edge_Cuts)
        s.SetWidth(mm(0.1))
        board.Add(s)

    k = r * (1 - 0.70710678)
    line((r, 0), (W - r, 0))
    line((W, r), (W, H - r))
    line((W - r, H), (r, H))
    line((0, H - r), (0, r))
    arc(None, (W - r, 0), (W - k, k), (W, r))
    arc(None, (W, H - r), (W - k, H - k), (W - r, H))
    arc(None, (r, H), (k, H - k), (0, H - r))
    arc(None, (0, r), (k, k), (r, 0))


def place():
    board = pcbnew.CreateEmptyBoard()
    board.SetCopperLayerCount(2)
    ds = board.GetDesignSettings()
    ds.m_MinClearance = mm(0.15)
    ds.m_TrackMinWidth = mm(0.15)
    ds.m_ViasMinSize = mm(0.5)
    ds.m_MinThroughDrill = mm(0.3)
    ds.m_CopperEdgeClearance = mm(0.2)
    ds.m_HoleClearance = mm(0.25)
    ds.m_HoleToHoleMin = mm(0.25)
    ds.m_SilkClearance = mm(0.0)
    ds.m_MinSilkTextHeight = mm(0.5)
    ds.m_MinSilkTextThickness = mm(0.08)

    netmap = {}
    for p in PARTS:
        for n in p["pins"].values():
            if n not in netmap:
                ni = pcbnew.NETINFO_ITEM(board, n)
                board.Add(ni)
                netmap[n] = ni

    for p in PARTS:
        lib, name = p["fp"].split(":")
        fp = pcbnew.FootprintLoad(fp_lib_path(lib), name)
        if fp is None:
            raise SystemExit("footprint not found: " + p["fp"])
        fp.SetReference(p["ref"])
        fp.SetValue(p["value"])
        x, y, rot = PLACE[p["ref"]]
        board.Add(fp)
        fp.SetPosition(pt(x, y))
        fp.SetOrientationDegrees(rot)
        fp.Reference().SetTextSize(pcbnew.VECTOR2I(mm(0.7), mm(0.7)))
        fp.Reference().SetTextThickness(mm(0.12))
        fp.Reference().SetVisible(False)  # too dense for refs on silk; see fab drawing
        for pad in fp.Pads():
            n = p["pins"].get(pad.GetNumber())
            if n:
                pad.SetNet(netmap[n])
        if p.get("dnp"):
            fp.SetAttributes(fp.GetAttributes() | pcbnew.FP_EXCLUDE_FROM_POS_FILES | pcbnew.FP_EXCLUDE_FROM_BOM)
        # LCSC/MPN fields for JLC-style BOMs
        fp.SetProperty("MPN", p.get("mpn", ""))
        fp.SetProperty("LCSC", p.get("lcsc", ""))

    outline(board)
    # no tracks/vias within 0.45 mm of the edge (the router only keeps 0.15 mm)
    e = 0.45
    # ...and no copper at all in the strip beside the antenna (right of the module, down to below it)
    rects = [(0, 0, W, e, False), (0, H - e, W, H, False), (0, 0, e, H, False), (W - e, 0, W, H, False),
             (DX - 1.5, 0, DX + 26.9, DY - 2.0, True)]   # nothing under the DevKit's antenna
    for x0, y0, x1, y1, nopour in rects:
        z = pcbnew.ZONE(board)
        z.SetIsRuleArea(True)
        z.SetDoNotAllowTracks(True)
        z.SetDoNotAllowVias(True)
        z.SetDoNotAllowCopperPour(nopour)
        z.SetDoNotAllowPads(False)
        z.SetDoNotAllowFootprints(False)
        ls = pcbnew.LSET()
        ls.AddLayer(pcbnew.F_Cu)
        ls.AddLayer(pcbnew.B_Cu)
        z.SetLayerSet(ls)
        ol = z.Outline()
        ol.NewOutline()
        for x, y in [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]:
            ol.Append(mm(OX + x), mm(OY + y))
        board.Add(z)
    for t, x, y, size, layer, rot in TEXTS:
        tx = pcbnew.PCB_TEXT(board)
        tx.SetText(t)
        tx.SetPosition(pt(x, y))
        tx.SetLayer({"F.SilkS": pcbnew.F_SilkS, "B.SilkS": pcbnew.B_SilkS}[layer])
        tx.SetTextSize(pcbnew.VECTOR2I(mm(size), mm(size)))
        tx.SetTextThickness(mm(size * 0.15))
        tx.SetTextAngleDegrees(rot)
        if layer.startswith("B."):
            tx.SetMirrored(True)
        board.Add(tx)
    return board


def write_project():
    """Net classes live in the .kicad_pro; freerouting reads them via the DSN."""
    import json
    pro = os.path.join(PRJ, "GradeCab.kicad_pro")
    d = json.load(open(pro)) if os.path.exists(pro) else {}
    d.setdefault("meta", {"filename": "GradeCab.kicad_pro", "version": 1})
    d["board"] = {"design_settings": {"rules": {
        "min_clearance": 0.15, "min_track_width": 0.15, "min_via_diameter": 0.5,
        "min_through_hole_diameter": 0.3, "min_copper_edge_clearance": 0.2,
        "min_hole_clearance": 0.25, "min_hole_to_hole": 0.25}}}
    d["net_settings"] = {
        "classes": [
            {"name": "Default", "clearance": 0.15, "track_width": 0.2, "via_diameter": 0.6,
             "via_drill": 0.3, "diff_pair_width": 0.2, "diff_pair_gap": 0.25,
             "microvia_diameter": 0.3, "microvia_drill": 0.1, "wire_width": 6, "bus_width": 12,
             "line_style": 0, "schematic_color": "rgba(0, 0, 0, 0.000)", "pcb_color": "rgba(0, 0, 0, 0.000)"},
            {"name": "Power", "clearance": 0.2, "track_width": 0.4, "via_diameter": 0.7,
             "via_drill": 0.35, "diff_pair_width": 0.2, "diff_pair_gap": 0.25,
             "microvia_diameter": 0.3, "microvia_drill": 0.1, "wire_width": 6, "bus_width": 12,
             "line_style": 0, "schematic_color": "rgba(0, 0, 0, 0.000)", "pcb_color": "rgba(0, 0, 0, 0.000)"},
            {"name": "Supply", "clearance": 0.15, "track_width": 0.3, "via_diameter": 0.6,
             "via_drill": 0.3, "diff_pair_width": 0.2, "diff_pair_gap": 0.25,
             "microvia_diameter": 0.3, "microvia_drill": 0.1, "wire_width": 6, "bus_width": 12,
             "line_style": 0, "schematic_color": "rgba(0, 0, 0, 0.000)", "pcb_color": "rgba(0, 0, 0, 0.000)"},
        ],
        "meta": {"version": 3},
        "net_colors": None,
        "netclass_assignments": None,
        "netclass_patterns": [{"netclass": "Power" if n in HV_NETS else "Supply", "pattern": n}
                              for n in sorted(POWER_NETS)],
    }
    json.dump(d, open(pro, "w"), indent=2)


def add_zone(board, layer, net, pts, priority=0):
    z = pcbnew.ZONE(board)
    z.SetLayer(layer)
    z.SetNet(board.FindNet(net))
    z.SetAssignedPriority(priority)
    z.SetLocalClearance(mm(0.25))
    z.SetMinThickness(mm(0.2))
    z.SetPadConnection(pcbnew.ZONE_CONNECTION_THERMAL)
    z.SetThermalReliefGap(mm(0.3))
    z.SetThermalReliefSpokeWidth(mm(0.35))
    z.SetIslandRemovalMode(pcbnew.ISLAND_REMOVAL_MODE_ALWAYS)
    ol = z.Outline()
    ol.NewOutline()
    for x, y in pts:
        ol.Append(mm(OX + x), mm(OY + y))
    board.Add(z)
    return z


def patch_dsn(dsn):
    """KiCad 7's headless DSN export puts every net in kicad_default at 0.2 mm.
    Rewrite the class section: 12 V side 0.4 mm, supply 0.3 mm, signals 0.2 mm."""
    import re
    t = open(dsn).read()
    t = t.replace("(clearance 200.1)\n      (clearance 200.1 (type default_smd))",
                  "(clearance 155)\n      (clearance 155 (type default_smd))", 1)
    i = t.index("(class kicad_default")
    j = t.index("(wiring")
    allnets = re.findall(r"\(net (\S+)\n", t[:i])
    sup = sorted(n for n in POWER_NETS if n not in HV_NETS)
    sig = [n for n in allnets if n not in POWER_NETS]

    def cls(name, nets, w, c):
        return (f"(class {name} {' '.join(nets)}\n      (circuit (use_via Via[0-1]_600:300_um))\n"
                f"      (rule (width {w}) (clearance {c}))\n    )\n    ")
    block = (cls("kicad_default", sig, 200, 155) + cls("Supply", sup, 300, 155) +
             cls("Power", sorted(HV_NETS), 400, 205))
    t = t[:i] + block + ")\n  " + t[j:]
    open(dsn, "w").write(t)


def import_ses(b, ses):
    """Minimal Specctra session reader (KiCad 7 python can only import SES in the GUI)."""
    import re
    t = open(ses).read()
    res = float(re.search(r"\(resolution um (\d+)\)", t).group(1))
    k = 1000.0 * res  # file units per mm
    i = t.index("(network_out")
    body = t[i:]
    ntr = nvia = 0
    for m in re.finditer(r'\(net ("[^"]*"|\S+)(.*?)\n      \)', body, re.S):
        name = m.group(1).strip('"')
        net = b.FindNet(name)
        for w in re.finditer(r"\(path (\S+) (\d+)\s+([-\d\s]+)\)", m.group(2)):
            layer = pcbnew.F_Cu if w.group(1) == "F.Cu" else pcbnew.B_Cu
            width = int(w.group(2)) / k
            nums = [int(v) for v in w.group(3).split()]
            pts = [(nums[q] / k, -nums[q + 1] / k) for q in range(0, len(nums), 2)]
            for a, c in zip(pts, pts[1:]):
                tr = pcbnew.PCB_TRACK(b)
                tr.SetStart(pcbnew.VECTOR2I(mm(a[0]), mm(a[1])))
                tr.SetEnd(pcbnew.VECTOR2I(mm(c[0]), mm(c[1])))
                tr.SetWidth(mm(width))
                tr.SetLayer(layer)
                tr.SetNet(net)
                b.Add(tr)
                ntr += 1
        for v in re.finditer(r'\(via "?Via\[0-1\]_(\d+):(\d+)_um"? (-?\d+) (-?\d+)', m.group(2)):
            via = pcbnew.PCB_VIA(b)
            via.SetPosition(pcbnew.VECTOR2I(mm(int(v.group(3)) / k), mm(-int(v.group(4)) / k)))
            via.SetWidth(mm(int(v.group(1)) / 1000))
            via.SetDrill(mm(int(v.group(2)) / 1000))
            via.SetNet(net)
            b.Add(via)
            nvia += 1
    print(f"imported {ntr} track segments, {nvia} vias")


def route(board_path):
    jar = os.environ.get("FREEROUTING_JAR", "/tmp/freerouting.jar")
    dsn = board_path.replace(".kicad_pcb", ".dsn")
    ses = board_path.replace(".kicad_pcb", ".ses")
    b = reload()
    if not pcbnew.ExportSpecctraDSN(b, dsn):
        raise SystemExit("DSN export failed")
    patch_dsn(dsn)
    if os.path.exists(ses):
        os.remove(ses)
    cmd = ["xvfb-run", "-a", "java", "-jar", jar, "-de", dsn, "-do", ses, "-mp", "60", "-dct", "0", "-da"]
    print(" ".join(cmd))
    subprocess.run(cmd, check=False, timeout=900, stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT)
    if not os.path.exists(ses):
        raise SystemExit("freerouting produced no .ses")
    import_ses(b, ses)
    os.remove(dsn)
    os.remove(ses)
    return b


def pour(b):
    full = [(0.2, 0.2), (W - 0.2, 0.2), (W - 0.2, H - 0.2), (0.2, H - 0.2)]
    add_zone(b, pcbnew.F_Cu, "GND", full)
    add_zone(b, pcbnew.B_Cu, "GND", full)
    pcbnew.ZONE_FILLER(b).Fill(b.Zones())
    # GND stitching: a via wherever both pours are solid for 0.9 mm around
    gnd = b.FindNet("GND")
    zf, zb = [z for z in b.Zones() if not z.GetIsRuleArea() and z.GetNetname() == "GND"][:2]
    placed = [pcbnew.ToMM(v.GetPosition()) for v in b.GetTracks() if isinstance(v, pcbnew.PCB_VIA)]
    n = 0
    y = 1.5
    while y < H - 1.0:
        x = 1.5
        while x < W - 1.0:
            p = pt(x, y)
            ring = [pt(x + dx, y + dy) for dx, dy in
                    [(0, 0), (0.9, 0), (-0.9, 0), (0, 0.9), (0, -0.9),
                     (0.64, 0.64), (-0.64, 0.64), (0.64, -0.64), (-0.64, -0.64)]]
            ok = all(z.HitTestFilledArea(l, q, 0) for z, l in ((zf, pcbnew.F_Cu), (zb, pcbnew.B_Cu))
                     for q in ring)
            near = any((px - OX - x) ** 2 + (py - OY - y) ** 2 < 2.0 ** 2 for px, py in placed)
            if ok and not near:
                v = pcbnew.PCB_VIA(b)
                v.SetPosition(p)
                v.SetWidth(mm(0.6))
                v.SetDrill(mm(0.3))
                v.SetNet(gnd)
                b.Add(v)
                placed.append((OX + x, OY + y))
                n += 1
            x += 5.0
        y += 5.0
    pcbnew.ZONE_FILLER(b).Fill(b.Zones())
    print("stitching vias:", n)


def reload():
    """board.Save() rewrites the .kicad_pro; put our net classes back and reload."""
    write_project()
    b = pcbnew.LoadBoard(BOARD)
    b.SynchronizeNetsAndNetClasses(True)
    return b


def unrouted(b):
    b.BuildConnectivity()
    return b.GetConnectivity().GetUnconnectedCount(True)


if __name__ == "__main__":
    mode = sys.argv[1] if len(sys.argv) > 1 else "place"
    place().Save(BOARD)
    b = reload()
    if mode == "route":
        b.Save(BOARD)
        for attempt in range(1, 6):
            b = route(BOARD)
            pour(b)
            left = unrouted(b)
            print(f"attempt {attempt}: {left} unrouted")
            if left == 0:
                break
            place().Save(BOARD)   # start again from the placed board
            reload().Save(BOARD)
        else:
            raise SystemExit("could not complete routing")
    b.Save(BOARD)
    write_project()
    print("wrote", BOARD)
