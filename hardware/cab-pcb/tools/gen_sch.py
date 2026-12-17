#!/usr/bin/env python3
"""Generate GradeCab.kicad_sch (+ GradeCab.kicad_sym) from design.py.

Every pin gets a net label at its end, so connectivity is exactly the
netlist in design.py; run  kicad-cli sch export netlist  to check.
"""
import os
import re
import sys
import uuid

sys.path.insert(0, os.path.dirname(__file__))
from design import PARTS  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.normpath(os.path.join(HERE, ".."))
KISYM = "/usr/share/kicad/symbols"
ROOT_UUID = "7c2e5d1a-3b84-4f0e-a9d6-2e1f0c8b5a37"
PROJECT = "GradeCab"


def uid():
    return str(uuid.uuid4())


# ---------------------------------------------------------------------------
# s-expression helpers
# ---------------------------------------------------------------------------
def sexpr_block(text, start):
    """Return text[start:end] for the balanced (...) starting at start."""
    depth = 0
    i = start
    in_str = False
    while i < len(text):
        c = text[i]
        if in_str:
            if c == "\\":
                i += 2
                continue
            if c == '"':
                in_str = False
        elif c == '"':
            in_str = True
        elif c == "(":
            depth += 1
        elif c == ")":
            depth -= 1
            if depth == 0:
                return text[start:i + 1]
        i += 1
    raise ValueError("unbalanced")


_libcache = {}


def lib_symbol(lib_id):
    lib, name = lib_id.split(":")
    if lib not in _libcache:
        _libcache[lib] = open(os.path.join(KISYM, lib + ".kicad_sym")).read()
    s = _libcache[lib]
    m = re.search(r'\n\s*\(symbol "%s"' % re.escape(name), s)
    if not m:
        raise KeyError(lib_id)
    blk = sexpr_block(s, s.index("(", m.start()))
    if "(extends" in blk:
        raise ValueError("extends not supported: " + lib_id)
    return blk.replace('(symbol "%s"' % name, '(symbol "%s"' % lib_id, 1)


def pins_of(symtext):
    """[(number, x, y, angle, type)] in symbol (y-up) coordinates."""
    out = []
    for m in re.finditer(r'\(pin (\w+) \w+\s*\(at ([-\d.]+) ([-\d.]+) ([-\d.]+)\)(.*?)\(number "([^"]*)"',
                         symtext, re.S):
        out.append((m.group(6), float(m.group(2)), float(m.group(3)), float(m.group(4)), m.group(1)))
    return out


# ---------------------------------------------------------------------------
# custom box symbols
# ---------------------------------------------------------------------------
def box_symbol(name, ref, left, right, top=(), bottom=(), w=20.32, h=None, desc=""):
    """left/right/top/bottom: lists of (number, name, type) or None for a gap.
    A tuple of several numbers stacks pins at one spot (first visible)."""
    n = max(len(left), len(right))
    if h is None:
        h = (n + 1) * 2.54 + (7.62 if bottom else 0)
    hw, hh = w / 2, h / 2
    L = 2.54
    pins = []

    def put(entries, x, y0, dx, dy, ang):
        for k, e in enumerate(entries):
            if e is None:
                continue
            nums, pname, ptype = e
            if isinstance(nums, str):
                nums = (nums,)
            for j, num in enumerate(nums):
                hide = " hide" if j else ""
                pins.append(f'(pin {ptype} line (at {x + dx * k:.2f} {y0 + dy * k:.2f} {ang}) (length {L}){hide} '
                            f'(name "{pname}" (effects (font (size 1.27 1.27)))) '
                            f'(number "{num}" (effects (font (size 1.27 1.27)))))')

    shift = 3.81 if bottom else 0  # keep side pins clear of bottom pin names
    ytop = (len(left) - 1) * 2.54 / 2 + shift
    put(left, -hw - L, ytop, 0, -2.54, 0)
    ytop = (len(right) - 1) * 2.54 / 2 + shift
    put(right, hw + L, ytop, 0, -2.54, 180)
    xl = -(len(top) - 1) * 2.54 / 2
    put(top, xl, hh + L, 2.54, 0, 270)
    xl = -(len(bottom) - 1) * 2.54 / 2
    put(bottom, xl, -hh - L, 2.54, 0, 90)
    body = (f'(symbol "{name}_0_1" (rectangle (start {-hw:.2f} {hh:.2f}) (end {hw:.2f} {-hh:.2f}) '
            f'(stroke (width 0.254) (type default)) (fill (type background))))')
    return (f'(symbol "GradeCab:{name}" (in_bom yes) (on_board yes)\n'
            f'  (property "Reference" "{ref}" (at {-hw:.2f} {hh + 1.27:.2f} 0) (effects (font (size 1.27 1.27)) (justify left)))\n'
            f'  (property "Value" "{name}" (at {-hw:.2f} {-hh - 1.27:.2f} 0) (effects (font (size 1.27 1.27)) (justify left top)))\n'
            f'  (property "Footprint" "GradeCab:{name}" (at 0 0 0) (effects (font (size 1.27 1.27)) hide))\n'
            f'  (property "Datasheet" "" (at 0 0 0) (effects (font (size 1.27 1.27)) hide))\n'
            f'  (property "ki_description" "{desc}" (at 0 0 0) (effects (font (size 1.27 1.27)) hide))\n'
            f'  {body}\n  (symbol "{name}_1_1" {" ".join(pins)})\n)')


L_NAMES = ["3V3", "EN", "IO36", "IO39", "IO34", "IO35", "IO32", "IO33", "IO25", "IO26", "IO27", "IO14",
           "IO12", "GND", "IO13", "IO9", "IO10", "IO11", "5V"]
R_NAMES = ["GND", "IO23", "IO22/SCL", "IO1/TX0", "IO3/RX0", "IO21/SDA", "GND", "IO19", "IO18", "IO5",
           "IO17/TX2", "IO16/RX2", "IO4", "IO0/BOOT", "IO2", "IO15", "IO8", "IO7", "IO6"]


def _ptype(nm):
    return "power_in" if nm in ("3V3", "5V", "GND") else "bidirectional"


CUSTOM = {
    "ESP32-DevKitC": box_symbol(
        "ESP32-DevKitC", "U",
        left=[(str(k + 1), nm, _ptype(nm)) for k, nm in enumerate(L_NAMES)],
        right=[(str(k + 20), nm, _ptype(nm)) for k, nm in enumerate(R_NAMES)], w=25.4,
        desc="Espressif ESP32-DevKitC, 38 pins (left header J1 = 1..19, right header J3 = 20..38)"),
}


def symbol_text(lib_id):
    lib, name = lib_id.split(":")
    if lib == "GradeCab":
        return CUSTOM[name]
    return lib_symbol(lib_id)


# ---------------------------------------------------------------------------
# placement (schematic mm, y down).  rot: 0/90/180/270
# ---------------------------------------------------------------------------
G = 2.54


def g(v):
    return round(v / G) * G


PLACE = {
    # row A: power
    "J1": (30, 60, 0), "F1": (52, 60, 0), "D1": (66, 60, 270), "D2": (80, 60, 270),
    "C1": (95, 60, 0), "C2": (108, 60, 0), "U1": (140, 60, 0), "C3": (170, 60, 0), "C4": (183, 60, 0),
    "D3": (200, 60, 270), "R9": (215, 60, 0), "D4": (228, 60, 90),
    "F2": (95, 90, 0), "JP1": (250, 60, 0), "JP2": (270, 60, 0),
    # row B: ESP32 + GNSS
    "U2": (90, 160, 0), "A1": (240, 160, 0), "R1": (175, 150, 0), "R2": (188, 150, 0),
    "J4": (330, 150, 0), "R3": (300, 150, 0), "R4": (313, 150, 0),
    # row C: CAN, I2C, swing
    "U3": (45, 240, 0), "C9": (80, 240, 0), "D5": (98, 240, 0), "R8": (118, 240, 0), "J2": (150, 240, 0),
    "J5": (200, 240, 0), "J6": (225, 240, 0),
    "J3": (270, 240, 0), "R5": (295, 240, 0), "R6": (310, 240, 0), "C10": (323, 240, 0),
    "H1": (340, 60, 0), "H2": (355, 60, 0), "H3": (370, 60, 0), "H4": (385, 60, 0),
}


def xform(px, py, rot):
    """symbol coords (y up) rotated CCW by rot, returned as schematic offset (y down)."""
    r = rot % 360
    if r == 0:
        x, y = px, py
    elif r == 90:
        x, y = -py, px
    elif r == 180:
        x, y = -px, -py
    else:
        x, y = py, -px
    return x, -y


def fmt(v):
    s = f"{v:.2f}".rstrip("0").rstrip(".")
    return "0" if s == "-0" else s


LABEL_JUST = {0: "left bottom", 90: "left bottom", 180: "right bottom", 270: "right bottom"}


def build():
    lib_ids = sorted({p["sym"] for p in PARTS} | {"power:PWR_FLAG"})
    libsyms = {lid: symbol_text(lid) for lid in lib_ids}
    items = []
    labels = []
    nocon = []

    def place_symbol(lib_id, ref, value, fp, x, y, rot, pinnets, fields, dnp=False, ref_hidden=False):
        st = libsyms[lib_id]
        x, y = g(x), g(y)
        props = []
        two_pin = len(pins_of(st)) <= 3 and "GradeCab" not in lib_id
        if two_pin:
            rpos = (x + 2.54, y - 1.27)
            vpos = (x + 2.54, y + 1.27)
            just = "(justify left)"
        else:
            m = re.search(r'\(property "Reference" "[^"]*" \(at ([-\d.]+) ([-\d.]+)', st)
            m2 = re.search(r'\(property "Value" "[^"]*" \(at ([-\d.]+) ([-\d.]+)', st)
            rpos = (x + float(m.group(1)), y - float(m.group(2)))
            vpos = (x + float(m2.group(1)), y - float(m2.group(2)))
            just = "(justify left)"
        hid = " hide" if ref_hidden else ""
        props.append(f'(property "Reference" "{ref}" (at {fmt(rpos[0])} {fmt(rpos[1])} 0) (effects (font (size 1.27 1.27)) {just}{hid}))')
        props.append(f'(property "Value" "{value}" (at {fmt(vpos[0])} {fmt(vpos[1])} 0) (effects (font (size 1.27 1.27)) {just}{hid}))')
        props.append(f'(property "Footprint" "{fp}" (at {fmt(x)} {fmt(y)} 0) (effects (font (size 1.27 1.27)) hide))')
        props.append(f'(property "Datasheet" "" (at {fmt(x)} {fmt(y)} 0) (effects (font (size 1.27 1.27)) hide))')
        for k, v in fields.items():
            props.append(f'(property "{k}" "{v}" (at {fmt(x)} {fmt(y)} 0) (effects (font (size 1.27 1.27)) hide))')
        pin_uuids = []
        for num, px, py, pang, ptype in pins_of(st):
            pin_uuids.append(f'(pin "{num}" (uuid {uid()}))')
            dx, dy = xform(px, py, rot)
            ex, ey = round(x + dx, 2), round(y + dy, 2)
            net = pinnets.get(num)
            if net is None:
                if ptype != "no_connect":
                    nocon.append((ex, ey))
                continue
            lang = int((pang + rot + 180) % 360)
            labels.append((net, ex, ey, lang))
        items.append(
            f'(symbol (lib_id "{lib_id}") (at {fmt(x)} {fmt(y)} {rot}) (unit 1) (in_bom yes) (on_board yes) '
            f'(dnp {"yes" if dnp else "no"}) (uuid {uid()})\n  ' + "\n  ".join(props) + "\n  " +
            " ".join(pin_uuids) +
            f'\n  (instances (project "{PROJECT}" (path "/{ROOT_UUID}" (reference "{ref}") (unit 1)))))')

    for p in PARTS:
        x, y, rot = PLACE[p["ref"]]
        fields = {"MPN": p.get("mpn", ""), "LCSC": p.get("lcsc", "")}
        place_symbol(p["sym"], p["ref"], p["value"], p["fp"], x, y, rot, p["pins"], fields, p.get("dnp", False))

    # PWR_FLAGs: nets fed only through passives / connectors
    for k, net in enumerate(["VIN_RAW", "VIN", "+5V", "+3V3", "GND"]):
        place_symbol("power:PWR_FLAG", f"#FLG0{k + 1}", "PWR_FLAG", "", 300 + 12.7 * k, 30, 0, {"1": net}, {},
                     ref_hidden=True)

    out = []
    for net, x, y, a in labels:
        out.append(f'(label "{net}" (at {fmt(x)} {fmt(y)} {a}) (fields_autoplaced) '
                   f'(effects (font (size 1.27 1.27)) (justify {LABEL_JUST[a]})) (uuid {uid()}))')
    for x, y in nocon:
        out.append(f'(no_connect (at {fmt(x)} {fmt(y)}) (uuid {uid()}))')

    notes = [
        (20, 20, "GradeCab rev A  -  cab controller carrier: ESP32-DevKitC + simpleRTK2B (GNSS 1) + CAN + 5 V supply"),
        (20, 26, "12 V in: PTC + 33 V TVS + reverse diode, TRACO TSR 1-2450 -> 5 V 1 A for DevKit, GNSS 1/2, swing sensor"),
        (20, 100, "D3 feeds the DevKit's 5V pin, so its USB can be plugged in with 12 V on. F2 = 12 V out to the nodes."),
        (20, 106, "JP1/JP2: leave open unless the shield needs power on Arduino VIN / 3V3. IOREF = 3.3 V (shield logic level)."),
        (20, 200, "GNSS 1 (simpleRTK2B UART1): D0 -> GPIO16 (RX2), GPIO17 (TX2) -> D1. 1k series resistors (5 V-safe)."),
        (20, 206, "GNSS 2 (UM982 dual antenna etc.): J4 3 = TX to GNSS RX (GPIO33), 4 = RX from GNSS TX (GPIO32). 3.3 V logic."),
        (20, 275, "R8: the controller is one end of the CAN bus (the last node bridges its own JP1)."),
        (20, 281, "Swing sensor 0-5 V: 10k/10k -> GPIO34 (ADC1). J5 = STEMMA QT / Qwiic for the Adafruit BNO085."),
    ]
    for x, y, t in notes:
        out.append(f'(text "{t}" (at {x} {y} 0) (effects (font (size 1.524 1.524)) (justify left bottom)) (uuid {uid()}))')

    sch = (f'(kicad_sch (version 20230121) (generator eeschema)\n'
           f'  (uuid {ROOT_UUID})\n  (paper "A3")\n'
           f'  (title_block (title "GradeCab - excavator grade control cab controller") (date "2026-12-17") (rev "A")\n'
           f'    (comment 1 "ESP32-DevKitC + simpleRTK2B carrier, SN65HVD230 CAN, TSR 1-2450 5 V, 9-36 V input")\n'
           f'    (comment 2 "Generated by tools/gen_sch.py from tools/design.py - edit design.py, not this file"))\n'
           f'  (lib_symbols\n' + "\n".join(libsyms[l] for l in lib_ids) + "\n  )\n" +
           "\n".join(items) + "\n" + "\n".join(out) + "\n"
           f'  (sheet_instances (path "/" (page "1")))\n)\n')
    open(os.path.join(OUT, PROJECT + ".kicad_sch"), "w").write(sch)

    # symbol library for the custom parts
    lib = "(kicad_symbol_lib (version 20220914) (generator gen_sch)\n" + "\n".join(
        CUSTOM[k].replace('(symbol "GradeCab:', '(symbol "', 1) for k in CUSTOM) + "\n)\n"
    open(os.path.join(OUT, "lib", "GradeCab.kicad_sym"), "w").write(lib)
    print("wrote", PROJECT + ".kicad_sch", len(items), "symbols", len(labels), "labels")


if __name__ == "__main__":
    build()
