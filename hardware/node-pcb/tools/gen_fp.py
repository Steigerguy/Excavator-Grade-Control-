#!/usr/bin/env python3
"""Write the project footprint library lib/GradeNode.pretty.

SCL3300-D01: DFL-12, body 8.6 x 7.0 mm, 1.00 mm pitch, lead span 7.6 mm.
  Pads 0.65 x 1.30 mm at +/-3.6315 mm row centres - the same land pattern as
  the open-source anyshake SCL3300-D01 EVB (built and working). Compare with
  the land pattern in Murata's SCL3300-D01 datasheet before ordering.
  Pin 1 bottom-left, pins counted counter-clockwise seen from the top.

ESP32-C3-MINI-1: Espressif's official footprint (github.com/espressif/kicad-libraries)
  copied in, with the 3D model path pointed at the project and an explicit
  antenna keep-out added.
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
LIB = os.path.normpath(os.path.join(HERE, "..", "lib", "GradeNode.pretty"))


def scl3300():
    pads = []
    for k in range(6):
        x = -2.5 + k
        pads.append(f'  (pad "{k + 1}" smd roundrect (at {x:.2f} 3.6315) (size 0.65 1.3) (layers "F.Cu" "F.Paste" "F.Mask") (roundrect_rratio 0.15))')
    for k in range(6):
        x = 2.5 - k
        pads.append(f'  (pad "{k + 7}" smd roundrect (at {x:.2f} -3.6315) (size 0.65 1.3) (layers "F.Cu" "F.Paste" "F.Mask") (roundrect_rratio 0.15))')
    silk = [
        "(fp_line (start -4.3 -3.5) (end -3.0 -3.5)", "(fp_line (start 3.0 -3.5) (end 4.3 -3.5)",
        "(fp_line (start -4.3 3.5) (end -3.0 3.5)", "(fp_line (start 3.0 3.5) (end 4.3 3.5)",
        "(fp_line (start -4.3 -3.5) (end -4.3 3.5)", "(fp_line (start 4.3 -3.5) (end 4.3 3.5)",
    ]
    silk = [s + ' (stroke (width 0.12) (type solid)) (layer "F.SilkS"))' for s in silk]
    fab = ['(fp_rect (start -4.3 -3.5) (end 4.3 3.5) (stroke (width 0.1) (type solid)) (fill none) (layer "F.Fab"))',
           '(fp_rect (start -4.6 -4.55) (end 4.6 4.55) (stroke (width 0.05) (type solid)) (fill none) (layer "F.CrtYd"))',
           '(fp_circle (center -3.4 4.75) (end -3.15 4.75) (stroke (width 0.12) (type solid)) (fill solid) (layer "F.SilkS"))']
    txt = ['(fp_text reference "REF**" (at 0 -5.4) (layer "F.SilkS") (effects (font (size 0.8 0.8) (thickness 0.12))))',
           '(fp_text value "SCL3300-D01" (at 0 0) (layer "F.Fab") (effects (font (size 0.8 0.8) (thickness 0.12))))']
    body = "\n  ".join(txt + silk + fab) + "\n" + "\n".join(pads)
    return ('(footprint "SCL3300-D01" (version 20221018) (generator gen_fp) (layer "F.Cu")\n'
            '  (descr "Murata SCL3300-D01 DFL-12 8.6x7.0mm P1.0mm, land pattern as anyshake SCL3300 EVB")\n'
            '  (attr smd)\n  ' + body + "\n)\n")


def esp32c3(src):
    s = open(src).read()
    s = re.sub(r'\(model "[^"]*"', '(model "${KIPRJMOD}/lib/3d/ESP32-C3-MINI-1.STEP"', s)
    # explicit antenna keep-out (no copper, tracks, vias, pours) both layers
    keep = ('  (zone (net 0) (net_name "") (layers "F&B.Cu") (hatch edge 0.5)\n'
            '    (connect_pads (clearance 0))\n    (min_thickness 0.25) (filled_areas_thickness no)\n'
            '    (keepout (tracks not_allowed) (vias not_allowed) (pads not_allowed) (copperpour not_allowed) (footprints allowed))\n'
            '    (fill (thermal_gap 0.5) (thermal_bridge_width 0.5))\n'
            '    (polygon (pts (xy -6.6 -8.3) (xy 6.6 -8.3) (xy 6.6 -2.75) (xy -6.6 -2.75))))\n')
    # drop any keepout zone already in the source; insert ours
    while "(zone" in s:
        i = s.index("(zone")
        depth = 0
        for j in range(i, len(s)):
            if s[j] == "(":
                depth += 1
            elif s[j] == ")":
                depth -= 1
                if depth == 0:
                    break
        s = s[:i] + s[j + 1:]
    k = s.rstrip().rfind(")")
    return s[:k] + keep + ")\n"


if __name__ == "__main__":
    os.makedirs(LIB, exist_ok=True)
    open(os.path.join(LIB, "SCL3300-D01.kicad_mod"), "w").write(scl3300())
    src = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "..", "lib", "src", "ESP32-C3-MINI-1.kicad_mod")
    open(os.path.join(LIB, "ESP32-C3-MINI-1.kicad_mod"), "w").write(esp32c3(src))
    print("wrote", LIB)
