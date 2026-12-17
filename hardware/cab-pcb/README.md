# GradeCab: the cab controller board

A carrier board for the controller in the cab. Everything that does the thinking plugs in:

- **ESP32-DevKitC** (38 pin) on two 19-pin sockets: runs `firmware/src/controller` (`pio run -e controller_local_bno085`).
- **ArduSimple simpleRTK2B** plugs on top of the Arduino Uno sockets: GNSS 1 (ZED-F9P, RTK over NTRIP).
- **Adafruit BNO085** on a STEMMA QT / Qwiic cable: the cab turn rate for heading.

On the board itself: the 12 V input protection, a 5 V supply for everything, the CAN transceiver
that talks to the GradeNode sensor boards, the boom swing sensor input, and a second GNSS port for a
dual-antenna receiver (UM982) later.

![top](docs/pcb-top.png)

| | |
|---|---|
| Board | 120 × 72 mm, 2 layers, 1.6 mm, GND pour both sides. 4 × M3 holes 3.5 mm in from each corner (113 × 65 mm pattern). |
| Power | 9–36 V in. PTC fuse, SMAJ33A TVS, reverse-polarity Schottky, then a **TRACO TSR 1-2450** (36 V in, 5 V 1 A) for the DevKit, both GNSS ports and the swing sensor. The DevKit's own regulator makes the 3.3 V. |
| CAN | SN65HVD230, NUP2105L ESD, **120 Ω fitted**: the controller is one end of the bus (bridge JP1 on the GradeNode at the far end). 12 V out to the nodes through its own PTC (F2). |
| Box | Plastic lid or a plastic box, or at least keep metal away from the DevKit antenna (top right): WiFi to the tablet. About 125 × 80 mm inside and 35 mm deep for the stacked shield. |

## Connections

| Terminal | Pins | What |
|---|---|---|
| **J1** 12V IN | +, − | Switched 12 V from the machine (fuse it at the battery end too, 2–3 A). |
| **J2** CAN BUS | 12V, GND, H, L | To the first GradeNode (same order as the node's J1: 12 V, GND, CANH, CANL). |
| **J3** SWING | 5V, GND, SIG | Boom swing angle sensor, 0–5 V. 10k/10k divider into GPIO34. |
| **J4** GNSS2 | 5V, GND, TX, RX | Second receiver, e.g. a UM982 dual-antenna board. TX goes to the receiver's RX, RX comes from its TX. 3.3 V logic (1k series resistors). |
| **J5** QWIIC | STEMMA QT | Adafruit BNO085 (any STEMMA QT / Qwiic I2C board). |
| **J6** I2C | 3V3, GND, SCL, SDA | The same I2C on 2.54 mm pins, for breakouts without a Qwiic socket. |

| ESP32 pin | Use |
|---|---|
| GPIO26 / GPIO27 | CAN TX / RX |
| GPIO16 / GPIO17 | GNSS 1 RX2 / TX2 (simpleRTK2B UART1 on Arduino D0 / D1) |
| GPIO32 / GPIO33 | GNSS 2 RX / TX |
| GPIO21 / GPIO22 | I2C SDA / SCL (BNO085) |
| GPIO34 | Swing sensor (ADC1) |

These are the pins the controller firmware already uses (`firmware/platformio.ini`).

## Before ordering: check the simpleRTK2B against this board

ArduSimple's own pinout pages couldn't be read from where this was designed, so the board is built to
cope with either answer, but please check these on your simpleRTK2B (the silkscreen on the board, or
the ArduSimple hookup guide):

1. **Which Arduino pins carry the F9P's UART1.** The board assumes **D0 and D1** (the usual for an Uno
   shield: the shield transmits on D0, receives on D1). If it's the other way round, the firmware can swap
   RX/TX on the ESP32, so nothing on the board changes.
2. **How it takes power.** The board puts 5 V on the Arduino **5V** pin and 3.3 V on **IOREF** (so the
   shield's level shifters, if it has them, use 3.3 V logic). If your simpleRTK2B needs power on **VIN**,
   bridge **JP1**. If it needs 3.3 V on the Arduino **3V3** pin, bridge **JP2**. Leave both open otherwise.
3. **Fit.** Print `fab/GradeCab-placement.pdf` at 100 % and sit the simpleRTK2B on it: its pins must
   land on the Arduino sockets. (KiCad's own Arduino footprint is mirrored, so this board uses its own,
   built from Adafruit's Eagle library. This check is cheap insurance.)

4. **Screw terminal direction.** Open the board in KiCad and use the 3D view: the wire openings of
   J1–J4 should face the board edge.

## Parts you solder yourself (through-hole)

JLC places the small SMD parts (`fab/GradeCab-BOM.csv` + `GradeCab-CPL.csv`). These go in by hand:

| Ref | Part | Example (Digi-Key) |
|---|---|---|
| U2 sockets | 2 × 1×19 female header, 2.54 mm | Sullins PPTC191LFBN-RC |
| A1 sockets | Arduino R3 female header set: 1×10, 2 × 1×8, 1×6 | Sullins PPTC101LFBN-RC, PPTC081LFBN-RC ×2, PPTC061LFBN-RC |
| U1 | TRACO TSR 1-2450 | TSR 1-2450 |
| J1 | 2-way 5.08 mm screw terminal | Phoenix 1715721 |
| J2, J4 | 4-way 5.08 mm screw terminal | Phoenix 1715747 |
| J3 | 3-way 5.08 mm screw terminal | Phoenix 1715734 |
| J6 | 1×4 2.54 mm pin header (optional) | any |

Also buy: an **ESP32-DevKitC-32E** (WROOM module; GPIO16/17 are not free on WROVER boards), a
**STEMMA QT cable** for the BNO085, and M3 standoffs. Either DevKit width fits: the right-hand socket row
is drilled at both 25.4 mm (official DevKitC) and 22.86 mm (narrow clones). Solder the socket into the
row your DevKit needs.

The DevKit's USB can be plugged in while the board is on 12 V: D3 stops the laptop and the board's 5 V
from fighting.

## How it was made

Same flow as the GradeNode: `tools/design.py` is the netlist, and `tools/build.sh` generates the
footprints, schematic, placement, autorouting (freerouting), GND pours, DRC and fab files.
