#!/bin/bash
# Regenerate the whole GradeCab board from tools/design.py.
# Needs: KiCad 7 (kicad-cli + pcbnew python), Java 17+, xvfb-run (headless),
#        freerouting 1.9 jar in $FREEROUTING_JAR.
set -euo pipefail
cd "$(dirname "$0")/.."
: "${FREEROUTING_JAR:?set FREEROUTING_JAR to freerouting-1.9.0.jar}"

python3 tools/gen_fp.py
python3 tools/gen_sch.py
kicad-cli sch export netlist --format kicadsexpr -o /tmp/gradecab.net GradeCab.kicad_sch >/dev/null
python3 tools/check_netlist.py /tmp/gradecab.net          # schematic == design.py
python3 tools/gen_pcb.py route                             # place, autoroute, pour
rm -rf logs
python3 tools/drc.py GradeCab.kicad_pcb /tmp/gradecab-drc.rpt
python3 tools/fab.py
