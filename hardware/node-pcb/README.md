# GradeNode: one small board per link

ESP32-C3 + Murata SCL3300 inclinometer + CAN transceiver + 9–36 V supply on one **45 × 31 mm** board.
The same board goes on the cab, boom, stick, guide link and tilt bucket. Only the cab board gets the optional gyro chip.
The boom board also reads the **boom swing angle sensor** on J3 (rev B).

![top](docs/pcb-top.png)

| | |
|---|---|
| Board | 45 × 31 mm (rev B; rev A was 45 × 28 without J3), 2 layers, 1.6 mm FR-4, 1 oz copper, GND pour on both layers. Every part is SMD on the top side, so it can be machine assembled in one pass. |
| Rules | 0.2 mm signal tracks, 0.3 mm 3.3 V/GND, 0.4 mm 12 V side. 0.15 mm clearance (0.2 mm on the 12 V side). Vias are 0.6 mm with a 0.3 mm drill. Standard JLCPCB/PCBWay 2-layer capability. |
| Power | 9–36 V in (12 V or 24 V machines), roughly 15–30 mA at 12 V with the radio off (estimate). Input path: PTC fuse, then SMAJ33A TVS, then reverse-polarity Schottky, then LMR16006X 60 V buck to 3.3 V. |
| MCU | ESP32-C3-MINI-1-N4 module (RISC-V, TWAI CAN controller, native USB) |
| Sensor | SCL3300-D01, mode 4 (12000 LSB/g, 10 Hz low-pass). It sits in the middle of the board, away from the connector. |
| CAN | SN65HVD230 (3.3 V), NUP2105L ESD diodes, 120 Ω terminator on solder jumper JP1 |
| Gyro (cab only) | ICM-42688-P footprint (U5 + C14), not fitted (DNP) on the other boards. Firmware finds it by itself. |
| Swing input | J3: 0–5 V analog angle sensor, divided by 2 (R11/R12) into GPIO3, 100 nF filter. 12 V and 3.3 V on the connector to power the sensor. |
| Mounting | 3 × M2 holes |

## Connections

| Pad | What |
|---|---|
| **J1** (2 × 4, 2.54 mm) | Two cables in parallel, so the bus daisy-chains through the board. 1/2 = +12 V, 3/4 = GND, 5/6 = CANH, 7/8 = CANL. Solder the wires straight in (best against vibration), or fit a 2 × 4 header. |
| **J2** (1 × 8, 1.27 mm pads) | Programming: 1 = 3V3, 2 = GND, 3 = USB D−, 4 = USB D+, 5 = EN, 6 = BOOT, 7 = U0TX, 8 = U0RX |
| **J3** (1 × 4, 2.54 mm) | Boom swing angle sensor, boom board only: 1 = +12 V (protected, after the fuse and diode), 2 = +3.3 V, 3 = signal (0–5 V), 4 = GND. Pin 1 is the square pad, next to the SWING label. Leave it empty on the other boards. |
| **JP1** | CAN terminator. Bridge it with solder on the **last node of the chain only**. The controller is the other end. |
| LED | Blinks about 1.5 Hz while it is sending (GPIO21 on rev B, so it also flickers at boot) |

## Building one per link

| Board | Fit |
|---|---|
| cab | everything **plus U5 (ICM-42688-P) and C14**. The gyro is what makes swing heading fast. |
| boom | everything except U5 and C14, swing sensor wired to J3, then `swing on` on the serial console |
| stick, guide link, tilt | everything except U5 and C14 |
| last node on the chain | also bridge JP1 |

## Ordering

`fab/` holds the files:

- `GradeNode-gerbers.zip`: upload to the PCB house as is.
- `GradeNode-BOM.csv` and `GradeNode-CPL.csv`: for assembly. The CPL leaves out the not-fitted parts, J1/J2 and JP1.
- `GradeNode-schematic.pdf`

**Part numbers.** Only two LCSC numbers are filled in, the ones I'm sure of: ESP32-C3-MINI-1-N4 is **C2838502** and SN65HVD230DR is **C12084**.
Every other line says `verify`. Pick those parts in the assembler's catalogue from the value, package and MPN columns.
The SCL3300 often isn't stocked by assembly houses. If so, order it from Mouser or DigiKey and solder it yourself:
it has gull-wing leads at 1 mm pitch, so it's easy with an iron. Leave U4 out of the assembly order in that case.

In the assembler's preview, **check the rotation of every IC, both diodes and the LED** before paying. Rotation offsets vary between houses.

## Box and mounting

- A small die-cast aluminium box with a gasket and at least **47 × 33 mm inside**. Use one or two cable glands (M12) for the bus cable(s).
- Bolt the board flat on M2 standoffs. The firmware doesn't care which way the board points: set the axes on the tablet.
  Check it with `show` on the serial console: with the board flat and the chip side up, it should read **z ≈ +1**.
- Spray conformal coating over the board, but keep it off J2 if you want to reprogram later. Don't pot it hard:
  the SCL3300 is stress sensitive, and hard potting shifts its offset with temperature.
- A metal box blocks the ESP32 antenna. That's fine on CAN. The optional ESP-NOW radio link needs a plastic lid.

## Programming

1. Power the board from 12 V on J1.
2. Wire a cut USB cable to J2: GND, D− (usually white), D+ (usually green). Don't connect the USB 5 V wire.
3. First flash only: short **BOOT (J2 pin 6) to GND** while you apply power.
4. `cd firmware && pio run -e node_c3 -t upload` (rev A boards: `-e node_c3_revA`)
5. Open a serial monitor over the same USB lead and set the role, e.g. `role boom`. On the boom board with a swing sensor, also `swing on`.

## How it was made and checked

Everything is generated from **`tools/design.py`**, which is the single source for the netlist. `tools/build.sh` regenerates all of it:
footprints, schematic, placement, autorouting (freerouting) with GND pours and stitching, DRC, and the fab files.

- The netlist exported from the schematic matches `design.py`: 31 nets, 0 mismatches (`tools/check_netlist.py`).
- KiCad 7 DRC on the routed board: **0 errors, 0 warnings, 0 unconnected**.
- The `node_c3` firmware compiles for the ESP32-C3 (arduino-esp32 2.0.17, the same core PlatformIO espressif32 6.9 uses).

## Swing sensor (J3)

Any rotary angle sensor with a **0–5 V (or 0.5–4.5 V) output** works, powered from 12 V (pin 1) or 3.3 V (pin 2):
an industrial Hall rotary sensor (the steering-angle kind used for autosteer), or a 3.3 V AS5600-type magnetic sensor.
Avoid sensors that only run on 5 V: the board has no 5 V supply.

- Mount it on the swing-bracket **kingpin** (the vertical pin the boom swings on), with the shaft on the pin axis,
  or drive it through a short arm and link. Pick the mounting so the boom-straight reading is near the **middle** of the
  sensor's range. 0 V reads as "not connected".
- After the ÷2 divider, one ADC count is about 1.2 mV at the sensor, and the firmware averages 16 readings. With a
  0.5–4.5 V / 360° sensor that's about 0.1°, or about 7 mm sideways at 4 m reach.
- Shielded 3- or 4-core cable from the kingpin to the boom box. Ground the shield at the board end only.

## Please review before ordering

This is the second revision (rev B adds J3), and I couldn't check everything against the original datasheets from here. Open it in **KiCad 7 or newer** and check:

1. **SCL3300 footprint.** The land pattern is taken from the open-source anyshake SCL3300-D01 EVB, which has been built and works,
   and it matches the pin order of two other community footprints. Murata's datasheet wasn't reachable from here.
   Compare it with the land pattern in the datasheet.
2. **Buck.** R1/R2 assume LMR16006 V<sub>FB</sub> = 0.765 V (giving 3.31 V). The 22 µH inductor and 2 × 22 µF capacitors suit the
   700 kHz "X" version. Check them against the TI datasheet. The VIN capacitor, regulator and catch diode loop is compact, but it was autorouted.
3. **ICM-42688-P (cab only).** Its reserved pins 2/3/7/10/11 are tied to GND, and it uses KiCad's generic LGA-14 3 × 2.5 mm footprint.
   Check the pin-1 corner against the datasheet. Also check the gyro axes against the SCL3300 axes (see `Icm42688Gyro.h`):
   Z lines up, and X/Y can be remapped with build flags.
4. **24 V machines.** The supply is fine up to 36 V, but SN65HVD230 bus pins are only rated −4…+16 V. If a CAN wire could short to 24 V,
   use a high-voltage-tolerant 3.3 V transceiver with the same pinout, or add series protection.
5. The ESP32-C3 footprint and 3D model come from Espressif's KiCad library (github.com/espressif/kicad-libraries, CC-BY-SA 4.0).
