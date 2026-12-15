#!/bin/bash
# Regenerate the whole GradeNode board from tools/design.py.
# Needs: KiCad 7 (kicad-cli + pcbnew python), Java 17+, xvfb-run (headless),
#        freerouting 1.9 jar in $FREEROUTING_JAR.
set -euo pipefail
cd "$(dirname "$0")/.."
: "${FREEROUTING_JAR:?set FREEROUTING_JAR to freerouting-1.9.0.jar}"

python3 tools/gen_fp.py
python3 tools/gen_sch.py
kicad-cli sch export netlist --format kicadsexpr -o /tmp/gradenode.net GradeNode.kicad_sch >/dev/null
python3 tools/check_netlist.py /tmp/gradenode.net          # schematic == design.py
python3 tools/gen_pcb.py route                             # place, autoroute, pour
rm -rf logs
python3 tools/drc.py GradeNode.kicad_pcb /tmp/gradenode-drc.rpt
python3 tools/fab.py
