#!/usr/bin/env python3
"""Generate GradeNode.kicad_sch (+ GradeNode.kicad_sym) from design.py.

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
ROOT_UUID = "4d1c8a0e-7a51-4b8e-9d0a-6a3e0c2f1b10"
PROJECT = "GradeNode"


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
    return (f'(symbol "GradeNode:{name}" (in_bom yes) (on_board yes)\n'
            f'  (property "Reference" "{ref}" (at {-hw:.2f} {hh + 1.27:.2f} 0) (effects (font (size 1.27 1.27)) (justify left)))\n'
            f'  (property "Value" "{name}" (at {-hw:.2f} {-hh - 1.27:.2f} 0) (effects (font (size 1.27 1.27)) (justify left top)))\n'
            f'  (property "Footprint" "GradeNode:{name}" (at 0 0 0) (effects (font (size 1.27 1.27)) hide))\n'
            f'  (property "Datasheet" "" (at 0 0 0) (effects (font (size 1.27 1.27)) hide))\n'
            f'  (property "ki_description" "{desc}" (at 0 0 0) (effects (font (size 1.27 1.27)) hide))\n'
            f'  {body}\n  (symbol "{name}_1_1" {" ".join(pins)})\n)')


GND_PADS = tuple(str(n) for n in [1, 2, 11, 14] + list(range(36, 54)))
CUSTOM = {
    "ESP32-C3-MINI-1": box_symbol(
        "ESP32-C3-MINI-1", "U",
        left=[("3", "3V3", "power_in"), ("8", "EN/CHIP_PU", "input"), None,
              ("12", "GPIO0", "bidirectional"), ("13", "GPIO1", "bidirectional"),
              ("5", "GPIO2", "bidirectional"), ("6", "GPIO3", "bidirectional"),
              ("18", "GPIO4", "bidirectional"), ("19", "GPIO5", "bidirectional"),
              ("20", "GPIO6", "bidirectional"), ("21", "GPIO7", "bidirectional")],
        right=[("22", "GPIO8", "bidirectional"), ("23", "GPIO9/BOOT", "bidirectional"),
               ("16", "GPIO10", "bidirectional"), None,
               ("26", "GPIO18/USB_D-", "bidirectional"), ("27", "GPIO19/USB_D+", "bidirectional"),
               ("30", "GPIO20/U0RXD", "bidirectional"), ("31", "GPIO21/U0TXD", "bidirectional")],
        bottom=[(GND_PADS, "GND", "power_in")], w=25.4,
        desc="ESP32-C3 module, 4 MB flash, PCB antenna (NC pads omitted)"),
    "SCL3300-D01": box_symbol(
        "SCL3300-D01", "U",
        left=[("4", "VDD", "power_in"), ("9", "DVIO", "power_in"), None,
              ("2", "A_EXTC", "passive"), ("10", "D_EXTC", "passive")],
        right=[("5", "CSB", "input"), ("8", "SCK", "input"), ("7", "MOSI", "input"),
               ("6", "MISO", "output"), None],
        bottom=[("1", "AVSS", "power_in"), ("3", "RES", "passive"),
                ("11", "DVSS", "power_in"), ("12", "EMC_GND", "power_in")], w=17.78,
        desc="Murata 3-axis inclinometer, SPI"),
    "ICM-42688-P": box_symbol(
        "ICM-42688-P", "U",
        left=[("8", "VDD", "power_in"), ("5", "VDDIO", "power_in"), None,
              ("4", "INT1", "output"), ("9", "INT2", "bidirectional")],
        right=[("12", "CS", "input"), ("13", "SCLK", "input"), ("14", "SDI", "input"),
               ("1", "SDO", "output"), None],
        bottom=[("6", "GND", "power_in"), ("2", "RESV", "passive"), ("3", "RESV", "passive"),
                ("7", "RESV", "passive"), ("10", "RESV", "passive"), ("11", "RESV", "passive")],
        w=17.78, desc="TDK 6-axis IMU (gyro used for swing heading on the cab node)"),
}


def symbol_text(lib_id):
    lib, name = lib_id.split(":")
    if lib == "GradeNode":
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
    "J1": (30, 60, 0), "F1": (58, 60, 0), "D1": (73, 60, 270), "D2": (88, 60, 270),
    "C1": (103, 60, 0), "C2": (118, 60, 0), "U1": (150, 60, 0), "C3": (182, 60, 0),
    "D3": (197, 60, 270), "L1": (212, 60, 0), "C4": (227, 60, 0), "C5": (242, 60, 0),
    "R1": (257, 60, 0), "R2": (272, 60, 0),
    # row B: MCU
    "U2": (95, 150, 0), "C6": (170, 140, 0), "C7": (185, 140, 0), "R3": (200, 140, 0),
    "C8": (215, 140, 0), "R4": (230, 140, 0), "R5": (245, 140, 0), "R6": (260, 140, 0),
    "R7": (275, 140, 0), "D4": (290, 140, 90), "J2": (340, 150, 0),
    # row C: CAN + sensors
    "U3": (45, 232, 0), "C9": (80, 232, 0), "D5": (98, 232, 0), "JP1": (118, 232, 270),
    "R8": (133, 232, 0), "U4": (185, 232, 0), "C10": (220, 232, 0), "C11": (235, 232, 0),
    "C12": (250, 232, 0), "C13": (265, 232, 0), "R9": (280, 232, 0),
    "U5": (330, 232, 0), "C14": (365, 232, 0), "R10": (380, 232, 0),
    "H1": (340, 60, 0), "H2": (355, 60, 0), "H3": (370, 60, 0),
    # row D: boom swing sensor input (rev B)
    "J3": (300, 280, 0), "R11": (325, 280, 0), "R12": (340, 280, 0), "C15": (355, 280, 0),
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
        two_pin = len(pins_of(st)) <= 3 and "GradeNode" not in lib_id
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
    for k, net in enumerate(["VIN_RAW", "VIN", "+3V3", "GND"]):
        place_symbol("power:PWR_FLAG", f"#FLG0{k + 1}", "PWR_FLAG", "", 300 + 12.7 * k, 30, 0, {"1": net}, {},
                     ref_hidden=True)

    out = []
    for net, x, y, a in labels:
        out.append(f'(label "{net}" (at {fmt(x)} {fmt(y)} {a}) (fields_autoplaced) '
                   f'(effects (font (size 1.27 1.27)) (justify {LABEL_JUST[a]})) (uuid {uid()}))')
    for x, y in nocon:
        out.append(f'(no_connect (at {fmt(x)} {fmt(y)}) (uuid {uid()}))')

    notes = [
        (20, 20, "GradeNode rev B  -  one board per link (boom / stick / guide link / tilt / cab)"),
        (20, 26, "Power: 9-36 V in (12 V machine), PTC + 33 V TVS + reverse diode, LMR16006X buck -> 3.3 V"),
        (20, 95, "Buck: Vout = 0.765 V x (1 + R1/R2) = 3.31 V.  D3 is the catch diode (LMR16006 is non-synchronous)."),
        (20, 105, "J1 is two cables in parallel: daisy-chain IN and OUT. Pin 1/2 = +12V, 3/4 = GND, 5/6 = CANH, 7/8 = CANL."),
        (20, 190, "ESP32-C3 pins: GPIO0 CAN_TX, GPIO1 CAN_RX, GPIO3 swing sensor (ADC), GPIO21 LED + U0TX, GPIO4 CS gyro, GPIO5 MISO, GPIO6 SCK, GPIO7 MOSI, GPIO10 CS SCL3300."),
        (20, 196, "GPIO2/GPIO8 pulled high (boot straps). GPIO9 = BOOT: short to GND at power-up to force download mode."),
        (20, 202, "Program over native USB on J2 (D-/D+/GND) while the board is powered from 12 V."),
        (20, 270, "JP1: bridge ONLY on the node at the far end of the bus (the controller holds the other 120 R)."),
        (20, 276, "U5 + C14 (gyro) are DNP: fit them on the cab node only. Bus devices are 3.3 V."),
        (20, 285, "J3 boom swing angle sensor (boom node only): 12 V or 3.3 V supply, 0-5 V signal. R11/R12 halve it for GPIO3;"),
        (20, 291, "R11 also limits the current if the signal wire touches 12 V. Nothing plugged in reads 0 V (fault)."),
    ]
    for x, y, t in notes:
        out.append(f'(text "{t}" (at {x} {y} 0) (effects (font (size 1.524 1.524)) (justify left bottom)) (uuid {uid()}))')

    sch = (f'(kicad_sch (version 20230121) (generator eeschema)\n'
           f'  (uuid {ROOT_UUID})\n  (paper "A3")\n'
           f'  (title_block (title "GradeNode - excavator link sensor node") (date "2026-12-16") (rev "B")\n'
           f'    (comment 1 "ESP32-C3-MINI-1 + SCL3300 + SN65HVD230 CAN, 9-36 V input")\n'
           f'    (comment 2 "Generated by tools/gen_sch.py from tools/design.py - edit design.py, not this file"))\n'
           f'  (lib_symbols\n' + "\n".join(libsyms[l] for l in lib_ids) + "\n  )\n" +
           "\n".join(items) + "\n" + "\n".join(out) + "\n"
           f'  (sheet_instances (path "/" (page "1")))\n)\n')
    open(os.path.join(OUT, PROJECT + ".kicad_sch"), "w").write(sch)

    # symbol library for the custom parts
    lib = "(kicad_symbol_lib (version 20220914) (generator gen_sch)\n" + "\n".join(
        CUSTOM[k].replace('(symbol "GradeNode:', '(symbol "', 1) for k in CUSTOM) + "\n)\n"
    open(os.path.join(OUT, "lib", "GradeNode.kicad_sym"), "w").write(lib)
    print("wrote", PROJECT + ".kicad_sch", len(items), "symbols", len(labels), "labels")


if __name__ == "__main__":
    build()
