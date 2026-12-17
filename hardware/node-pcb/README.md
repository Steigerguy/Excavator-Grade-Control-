# GradeNode: one small board per link

ESP32-C3 + Murata SCL3300 inclinometer + CAN transceiver + 9–36 V supply on one **50 × 30 mm** board, with a **USB-C** socket for programming.
The same board goes on the cab, boom, stick, guide link and tilt bucket. Only the cab board gets the optional gyro chip.

![top](docs/pcb-top.png)

| | |
|---|---|
| Board | 50 × 30 mm, 2 layers, 1.6 mm FR-4, 1 oz copper, GND pour on both layers. Every part is SMD on the top side, so it can be machine assembled in one pass. |
| Rules | 0.2 mm signal tracks, 0.3 mm 3.3 V/GND, 0.4 mm 12 V side. 0.15 mm clearance (0.2 mm on the 12 V side). Vias are 0.6 mm with a 0.3 mm drill. Standard JLCPCB/PCBWay 2-layer capability. |
| Power | 9–36 V in (12 V or 24 V machines), roughly 15–30 mA at 12 V with the radio off (estimate). Input path: PTC fuse, then SMAJ33A TVS, then reverse-polarity Schottky, then LMR16006X 60 V buck to 3.3 V. |
| MCU | ESP32-C3-MINI-1-N4 module (RISC-V, TWAI CAN controller, native USB) |
| Sensor | SCL3300-D01, mode 4 (12000 LSB/g, 10 Hz low-pass). It sits in the middle of the board, away from the connector. |
| CAN | SN65HVD230 (3.3 V), NUP2105L ESD diodes, 120 Ω terminator on solder jumper JP1 |
| Gyro (cab only) | ICM-42688-P footprint (U5 + C14), not fitted (DNP) on the other boards. Firmware finds it by itself. |
| Mounting | 4 × M2 holes, 2.6 mm in from each corner (44.8 × 24.8 mm hole pattern). The strip right of the module (beside the antenna) has no copper. |

## Connections

| Pad | What |
|---|---|
| **J1** (2 × 4, 2.54 mm) | Two cables in parallel, so the bus daisy-chains through the board. 1/2 = +12 V, 3/4 = GND, 5/6 = CANH, 7/8 = CANL. Solder the wires straight in (best against vibration), or fit a 2 × 4 header. |
| **J3** (USB-C) | Programming and serial console. Also powers the board on the bench (no 12 V needed). Safe to plug in with 12 V on: D2 and D6 keep the two supplies apart. |
| **J2** (1 × 8, 1.27 mm pads) | Backup programming: 1 = 3V3, 2 = GND, 3 = USB D−, 4 = USB D+, 5 = EN, 6 = BOOT, 7 = U0TX, 8 = U0RX. Only needed if USB is ever unusable (USB-serial adapter on 7/8 + BOOT to GND). |
| **JP1** | CAN terminator. Bridge it with solder on the **last node of the chain only**. The controller is the other end. |
| LED | Blinks about 1.5 Hz while it is sending |

## Building one per link

| Board | Fit |
|---|---|
| cab | everything, and **optionally U5 (ICM-42688-P) and C14**. The gyro is what makes swing heading fast. Simpler: leave U5 off and put a BNO085 breakout on the controller (`controller_local_bno085`); it gives the turn rate and the cab board still gives the tilt. (U5 is already on every board if you ordered the `-gyro` BOM/CPL.) |
| boom, stick, guide link, tilt | everything except U5 and C14 |
| last node on the chain | also bridge JP1 |

## Ordering

`fab/` holds the files:

- `GradeNode-gerbers.zip`: upload to the PCB house as is.
- `GradeNode-BOM.csv` and `GradeNode-CPL.csv`: for JLCPCB assembly. Both hold only the parts the machine places,
  so the cab-only gyro (U5, C14), J1/J2 and JP1 aren't in them.
- `GradeNode-BOM-gyro.csv` and `GradeNode-CPL-gyro.csv`: the same with the **gyro fitted on every board**. Use this pair
  if you don't want to hot-air the tiny gyro onto the cab board yourself (an assembler can't fit it to just one board in a batch).
  It costs a few dollars a board. The firmware finds the gyro by itself. On the boom, stick and bucket boards it only helps the
  "moving / still" filtering; the controller uses the cab board's gyro for heading. Always upload the BOM and CPL **as a pair**.
- The CPL already has JLC's rotation/offset corrections baked in (U1, D5 +180°, U3 −90°, U2 moved 2.7 mm
  to its pad centre; see `JLC_FIX` in `tools/fab.py`). In JLC's placement preview, check every IC's pink dot
  sits on the silk pin-1 triangle and every diode's band is on the silk band side; if one is still off,
  rotate it there (or fix `JLC_FIX` and rerun `tools/fab.py`).
- `GradeNode-BOM-full.csv`: every part, with notes and the MPNs.
- `GradeNode-schematic.pdf`

**Part numbers.** The JLC BOMs use the manufacturer part numbers and LCSC numbers that JLCPCB matched on its own BOM check,
so the lines come up pre-selected. JLC warns ("the comment does not match") whenever the Comment column isn't the exact
manufacturer part number, which is why the Comment holds the MPN rather than the value. The values are in `GradeNode-BOM-full.csv`.
Still matched by JLC, so confirm them: **R1** (100 kΩ 1 % 0603, pick the Basic part).
**L1** is a Bourns SRP4020TA-220M on the 4 × 4 mm Sunlord footprint: same size class, check the pads in JLC's preview.
The SCL3300 often isn't stocked by assembly houses. If so, order it from Mouser or DigiKey and solder it yourself:
it has gull-wing leads at 1 mm pitch, so it's easy with an iron. Leave U4 unselected in the assembly order in that case. (When this was checked, JLC listed it as C22416657 at about C$29 each with no stock.)

In the assembler's preview, **check the rotation of every IC, both diodes and the LED** before paying. New in rev B: the USB-C socket's opening must face the board edge, and U6 (USBLC6) pin 1 must match the silk dot. Rotation offsets vary between houses.

## Box and mounting

- A small die-cast aluminium box with a gasket and at least **52 × 32 mm inside**. Use one or two cable glands (M12) for the bus cable(s).
- Bolt the board flat on M2 standoffs. The firmware doesn't care which way the board points: set the axes on the tablet.
  Check it with `show` on the serial console: with the board flat and the chip side up, it should read **z ≈ +1**.
- Spray conformal coating over the board, but keep it off J2 and out of the USB-C socket (J3). Don't pot it hard:
  the SCL3300 is stress sensitive, and hard potting shifts its offset with temperature.
- A metal box blocks the ESP32 antenna. That's fine on CAN. The optional ESP-NOW radio link needs a plastic lid.

## Programming

1. Plug a USB-C cable into J3. That's it: USB powers the board, no 12 V needed (it can also stay on the machine with 12 V on).
2. `cd firmware && pio run -e node_c3 -t upload`. A brand-new board flashes without touching BOOT: the ESP32-C3's
   built-in USB puts itself into download mode. (If a bad firmware ever stops that, hold BOOT, J2 pin 6, to GND while plugging in.)
3. Open a serial monitor over the same cable and set the role, e.g. `role boom`.

After that first flash, later firmware can be sent from the tablet over the CAN bus (Setup → *Node firmware (over CAN)*,
see the main README), so the USB port is only needed for the first flash or to recover a board.

On USB alone the buck runs from about 4.6 V; fine for programming and bench tests. On the machine the board runs from 12 V as usual.

## How it was made and checked

Everything is generated from **`tools/design.py`**, which is the single source for the netlist. `tools/build.sh` regenerates all of it:
footprints, schematic, placement, autorouting (freerouting) with GND pours and stitching, DRC, and the fab files.

- The netlist exported from the schematic matches `design.py`: 33 nets, 0 mismatches (`tools/check_netlist.py`).
- KiCad 7 DRC on the routed board: **0 errors, 0 unconnected**. The 2 warnings are the USB-C socket outline printed up to the edge, where the socket is meant to stick out 0.65 mm.
- The `node_c3` firmware compiles for the ESP32-C3 (arduino-esp32 2.0.17, the same core PlatformIO espressif32 6.9 uses).

## Please review before ordering

This is a first revision, and I couldn't check everything against the original datasheets from here. Open it in **KiCad 7 or newer** and check:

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
