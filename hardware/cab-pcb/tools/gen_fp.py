#!/usr/bin/env python3
"""Write the project footprint library lib/GradeCab.pretty.

Arduino_Uno_Shield: sockets for an Arduino Uno R3 shield (the simpleRTK2B), TOP VIEW.
  Coordinates from Adafruit's Eagle library package ARDUINOR3 (top view, y up), with y
  negated for KiCad. Note: KiCad's own Module:Arduino_UNO_R3 footprint is the mirror
  image of this (digital header and D0 end swapped side for side), so it is not used.
  Origin = Uno board corner on the power-header / DC-jack side, USB-jack side (left).
  Pad numbers match KiCad's MCU_Module:Arduino_UNO_R3 symbol.

DevKitC_38: sockets for an Espressif ESP32-DevKitC (38 pins, 2 x 19, 2.54 mm).
  Left row = header J1 (pin 1 = 3V3 at the antenna end), right row = header J3
  (pin 1 = GND at the antenna end), numbered 20..38 here. The right row is drilled
  twice, 25.4 mm (official DevKitC V4) and 22.86 mm (narrow clones), same pad numbers.
"""
import os

HERE = os.path.dirname(os.path.abspath(__file__))
LIB = os.path.normpath(os.path.join(HERE, "..", "lib", "GradeCab.pretty"))

PAD = '  (pad "{n}" thru_hole {shape} (at {x:.3f} {y:.3f}) (size 1.7 1.7) (drill 1.0) (layers "*.Cu" "*.Mask"))'


def line(x0, y0, x1, y1, layer, w):
    return (f'  (fp_line (start {x0:.3f} {y0:.3f}) (end {x1:.3f} {y1:.3f}) '
            f'(stroke (width {w}) (type solid)) (layer "{layer}"))')


def text(t, x, y, layer, size=1.0, rot=0):
    return (f'  (fp_text user "{t}" (at {x:.3f} {y:.3f} {rot}) (layer "{layer}") '
            f'(effects (font (size {size} {size}) (thickness {size * 0.15:.2f}))))')


# (pad number, name, x, y) in Eagle top-view mm, y up
UNO = [
    (1, "NC", 27.94, 2.54), (2, "IOREF", 30.48, 2.54), (3, "RST", 33.02, 2.54), (4, "3V3", 35.56, 2.54),
    (5, "5V", 38.1, 2.54), (6, "GND", 40.64, 2.54), (7, "GND", 43.18, 2.54), (8, "VIN", 45.72, 2.54),
    (9, "A0", 50.8, 2.54), (10, "A1", 53.34, 2.54), (11, "A2", 55.88, 2.54), (12, "A3", 58.42, 2.54),
    (13, "A4", 60.96, 2.54), (14, "A5", 63.5, 2.54),
    (15, "D0", 63.5, 50.8), (16, "D1", 60.96, 50.8), (17, "D2", 58.42, 50.8), (18, "D3", 55.88, 50.8),
    (19, "D4", 53.34, 50.8), (20, "D5", 50.8, 50.8), (21, "D6", 48.26, 50.8), (22, "D7", 45.72, 50.8),
    (23, "D8", 41.656, 50.8), (24, "D9", 39.116, 50.8), (25, "D10", 36.576, 50.8), (26, "D11", 34.036, 50.8),
    (27, "D12", 31.496, 50.8), (28, "D13", 28.956, 50.8), (29, "GND", 26.416, 50.8), (30, "AREF", 23.876, 50.8),
    (31, "SDA", 21.336, 50.8), (32, "SCL", 18.796, 50.8),
]
UNO_HOLES = [(13.97, 2.54), (15.24, 50.8), (66.04, 7.62), (66.04, 35.56)]
UNO_OUTLINE = [(0, 0), (66.04, 0), (66.04, 2.54), (68.58, 5.08), (68.58, 37.846), (66.04, 40.386),
               (66.04, 51.816), (64.516, 53.34), (0, 53.34), (0, 0)]


def arduino():
    out = ['(footprint "Arduino_Uno_Shield" (version 20221018) (generator gen_fp) (layer "F.Cu")',
           '  (descr "Arduino Uno R3 shield sockets, top view (Adafruit ARDUINOR3 coordinates)")',
           '  (attr through_hole)',
           '  (fp_text reference "REF**" (at 34 -55.3) (layer "F.SilkS") hide (effects (font (size 1 1) (thickness 0.15))))',
           '  (fp_text value "Arduino_Uno_Shield" (at 34 -26.7) (layer "F.Fab") (effects (font (size 1 1) (thickness 0.15))))']
    for (a, b) in zip(UNO_OUTLINE, UNO_OUTLINE[1:]):
        out.append(line(a[0], -a[1], b[0], -b[1], "F.Fab", 0.1))
        out.append(line(a[0], -a[1], b[0], -b[1], "F.SilkS", 0.12))
    # courtyard only around the two header rows: low SMD parts may sit under the shield
    for x0, x1, y in ((26.6, 64.85, 2.54), (17.45, 64.85, 50.8)):
        out.append(f'  (fp_rect (start {x0} {-y + 1.35}) (end {x1} {-y - 1.35}) (stroke (width 0.05) (type solid)) (fill none) (layer "F.CrtYd"))')
    for n, name, x, y in UNO:
        shape = "rect" if n in (1, 15) else "circle"
        out.append(PAD.format(n=n, shape=shape, x=x, y=-y))
        ty = -y - 2.3 if y < 10 else -y + 2.3   # labels inside the header rows
        out.append(text(name, x, ty, "F.SilkS", 0.8, 90))
    for x, y in UNO_HOLES:
        out.append(f'  (pad "" np_thru_hole circle (at {x:.3f} {-y:.3f}) (size 3.2 3.2) (drill 3.2) (layers "*.Cu" "*.Mask"))')
    out.append(text("simpleRTK2B / Arduino shield - TOP VIEW", 34.3, -30, "F.SilkS", 1.2))
    out.append(text("USB/SMA side of shield", 5.5, -26.7, "F.SilkS", 1.0, 90))
    out.append(")")
    return "\n".join(out) + "\n"


def devkit():
    out = ['(footprint "DevKitC_38" (version 20221018) (generator gen_fp) (layer "F.Cu")',
           '  (descr "ESP32-DevKitC sockets, 2x19 2.54 mm; right row drilled at 25.4 and 22.86 mm")',
           '  (attr through_hole)',
           '  (fp_text reference "REF**" (at 12.7 -10.5) (layer "F.SilkS") hide (effects (font (size 1 1) (thickness 0.15))))',
           '  (fp_text value "ESP32-DevKitC" (at 12.7 22.86 90) (layer "F.Fab") (effects (font (size 1 1) (thickness 0.15))))']
    x0, x1, y0, y1 = -1.25, 26.65, -8.6, 47.0   # board outline incl. antenna overhang
    for a, b in [((x0, y0), (x1, y0)), ((x1, y0), (x1, y1)), ((x1, y1), (x0, y1)), ((x0, y1), (x0, y0))]:
        out.append(line(a[0], a[1], b[0], b[1], "F.Fab", 0.1))
        out.append(line(a[0], a[1], b[0], b[1], "F.SilkS", 0.12))
    out.append(f'  (fp_rect (start {x0 - 0.25} {y0 - 0.25}) (end {x1 + 0.25} {y1 + 0.25}) (stroke (width 0.05) (type solid)) (fill none) (layer "F.CrtYd"))')
    for k in range(19):
        y = 2.54 * k
        out.append(PAD.format(n=k + 1, shape="rect" if k == 0 else "circle", x=0.0, y=y))
        for x in (25.4, 22.86):
            out.append(PAD.format(n=k + 20, shape="rect" if k == 0 else "circle", x=x, y=y))
    left = ["3V3", "EN", "36", "39", "34", "35", "32", "33", "25", "26", "27", "14", "12", "GND", "13", "9", "10", "11", "5V"]
    right = ["GND", "23", "22", "TX", "RX", "21", "GND", "19", "18", "5", "17", "16", "4", "0", "2", "15", "8", "7", "6"]
    for k in range(19):
        out.append(text(left[k], 2.6, 2.54 * k, "F.SilkS", 0.8))
        out.append(text(right[k], 19.9, 2.54 * k, "F.SilkS", 0.8))
    out.append(text("ANTENNA", 12.7, -6.0, "F.SilkS", 1.2))
    out.append(text("ESP32-DevKitC (38 pin)", 12.7, 20.0, "F.SilkS", 1.2, 90))
    out.append(text("USB", 12.7, 45.2, "F.SilkS", 1.2))
    out.append(")")
    return "\n".join(out) + "\n"


if __name__ == "__main__":
    os.makedirs(LIB, exist_ok=True)
    open(os.path.join(LIB, "Arduino_Uno_Shield.kicad_mod"), "w").write(arduino())
    open(os.path.join(LIB, "DevKitC_38.kicad_mod"), "w").write(devkit())
    print("wrote", LIB)
