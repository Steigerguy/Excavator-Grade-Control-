# Excavator Grade Control

DIY grade control for a mini excavator (built around a Sunward SWE35UF):
**3D with one RTK antenna + NTRIP**, falling back to **2D benchmark mode** indoors or without a fix.
Gravity sensors on the cab, boom, stick, bucket linkage and an optional **tilt / wrist bucket**, wired on a
**CAN bus** like the commercial systems. An ESP32 in the cab works out where the cutting edge is and shows
cut/fill on a tablet.

```
                         CAN bus (4-wire: 12V, GND, CAN-H, CAN-L, daisy-chained)
 [controller]──[cab node]──[boom node]──[stick box]──┬── short cable ── [guide-link sensor]
  ESP32 + CAN      ESP32       ESP32       ESP32     └── short cable ── [tilt sensor]
  + F9P (UART)    +SCL3300    +SCL3300    +SCL3300        (SCL3300 boards only, tiny boxes)
      │
      ├── WiFi AP "GradeControl"  ──> tablet browser  http://192.168.4.1
      └── WiFi to phone hotspot   ──> NTRIP caster (RTK corrections -> F9P)
```

## What it does

| | |
|---|---|
| **3D** (RTK fixed) | True elevation of the cutting edge. Grade = a point + depth, with optional slope along a direction and cross slope. No benchmark, no bench transfer. Track anywhere and you're still on the same grade. |
| **Heading from one antenna** | While you swing, the antenna traces a circle around the swing centre. The controller fits that circle (using the cab gyro) and gets heading from it. No second antenna. After you track, one swing of about 90° re-learns it. |
| **2D HOLD** | If RTK drops out (trees, buildings, cell signal), it keeps the current grade in 2D so you can keep digging. Don't track until the fix is back. |
| **2D** (indoors / no GNSS) | Benchmark, depth, slope along the arm, bench transfer. |
| **Tilt / wrist bucket** | Left/right corner cut/fill, tilt angle, cutting-edge cross slope. |
| **Boom swing (offset boom)** | An angle sensor on the swing-bracket kingpin, wired straight to the controller in the cab. The arm is turned about the kingpin, so the tip lands in the right place sideways (3D slopes, lines, "slope direction = arm now"). Without it, flat grade is still right. |
| **Bucket profiles** | Save each bucket (digging, ditching, tilt) with its own sizes and tilt settings and pick it from the tablet. Plug in the tilt bucket and its profile is selected automatically. Unplug it and the controller goes back to the last plain bucket and asks which one is on. |
| **Linkage bucket sensor** | The sensor lives on the guide link (better protected). The bucket angle comes from solving the four-bar linkage, so swapping buckets only means changing the bucket dimensions. |
| **Tablet** | Big cut/fill, light bar, tones like a laser receiver, side view, status chips (mode, RTK, NTRIP, heading). |
| **Calibration from the tablet** | Tape measure or digital level per link, cab level, tilt zero, known-elevation check, and a touch-point accuracy check. |

---

## Hardware

**Easiest: the GradeNode PCB** ([`hardware/node-pcb`](hardware/node-pcb/README.md)). It puts an ESP32-C3, SCL3300, CAN transceiver
and a 9–36 V supply on one 50 × 30 mm board (4 × M2 holes, USB-C for programming), one per link, with 12 V and CAN in on 4 wires. The cab board also carries an ICM-42688 gyro
for fast swing heading. Flash it with `pio run -e node_c3`. Everything below about breakout boards still works if you'd rather hand-wire.

**In the cab: the GradeCab board** ([`hardware/cab-pcb`](hardware/cab-pcb/README.md)). A carrier for the controller:
an ESP32-DevKitC and an ArduSimple simpleRTK2B plug in, the Adafruit BNO085 connects on a STEMMA QT cable, and the board
has the 12 V supply, CAN, the boom swing input and a second GNSS port (for a UM982 dual-antenna receiver later).

| Qty | Part | Notes |
|---|---|---|
| 4 | ESP32 dev board (ESP32-WROOM, e.g. DevKitC) | Controller, cab node, boom node, stick box |
| 4 | SN65HVD230 CAN transceiver board (3.3 V) | One per ESP32 |
| 5–6 | **SCL3300** inclinometer breakout | Cab, boom, stick, guide link, (tilt). BNO085 works too (see below). |
| 1 | u-blox **F9P** (ArduSimple simpleRTK2B or similar) + survey antenna | Single antenna on the house |
| — | 4-core oil-resistant cable, Deutsch DT 4-pin plugs, two 120 Ω terminators | The CAN bus |
| — | 6-core shielded cable + small sealed boxes | Stick box → remote sensors on the guide link and tilt bucket |
| — | 12 V → 5 V buck converters, IP67 boxes | One per ESP32 node |
| 1 | Tablet (Android / iPad) with a RAM mount | Any browser |
| 1 | Phone hotspot or cab LTE router | Internet for NTRIP |

### Which sensor?
- **SCL3300 (recommended):** an industrial inclinometer, about 0.01–0.05° and stable with temperature, so about **±1 cm** at the bucket.
  It runs over SPI, so **one ESP32 can read up to 3**. The stick box reads the stick sensor plus remote boards on the guide link and the tilt bucket.
- **BNO085:** fused gravity plus a gyro, but only about 0.3–1° absolute, so expect **±2–5 cm**. One per ESP32 (a library limitation), and I2C only reaches about 30 cm of cable.
- **Cab gyro:** heading tracking during fast swings uses the cab node's gyro. The SCL3300 has no gyro, so with an SCL3300 cab node the heading
  learns from the circle alone. That works, but it's slower and noisier. **Cheapest way to get the gyro: a BNO085 breakout on the controller**
  (I2C: SDA 21, SCL 22, 3.3 V, GND; build `controller_local_bno085`). The controller box is on the cab, so it turns with the
  house, and it can sit at any angle. With a GradeNode cab board on the bus, the GradeNode gives the cab **tilt** (SCL3300,
  far more accurate) and the BNO085 only gives the **turn rate** for heading. With no cab board, the BNO085 does both.
  A cab node's own gyro (ICM-42688 fitted) is used first if there is one. The web page shows which gyro is in use.
  The cab's tilt accuracy matters more in 3D, because the antenna is up on the roof.

### Wiring

**CAN bus (every node and the controller):** ESP32 GPIO26 → transceiver CTX, GPIO27 ← CRX, 3V3, GND.
Run CAN-H/CAN-L as a twisted pair together with 12 V/GND in one 4-core cable, daisy-chained node to node
(Deutsch DT: 1 = 12 V, 2 = GND, 3 = CAN-H, 4 = CAN-L). Fit a **120 Ω terminator at each end** of the chain: the controller and the last node.
Most SN65HVD230 boards already have one; remove it on the nodes in the middle. The bus runs at 250 kbit/s.

**SCL3300 (SPI):** SCK 18, MISO 19, MOSI 23, 3V3, GND. Chip-select: **CS 5** for the sensor inside the box, **CS 4** for remote sensor 2
(guide link), **CS 32** for remote sensor 3 (tilt). Remote sensors use shielded 6-core cable (3V3, GND, SCK, MOSI, MISO, CS) up to
about 1.5 m, with the shield grounded at the ESP32 end only. The SPI clock is 1 MHz for long cables (`SCL_SPI_HZ`).

**BNO085 (I2C):** SDA 21, SCL 22, 3V3, GND. Keep it on the same board as the ESP32.

**F9P → controller:** F9P TX → ESP32 GPIO16, F9P RX ← GPIO17, GND. On a simpleRTK2B, use the UART1 pins (TX1/RX1) or the XBee socket (UART2).
The baud rate is found automatically, and by default the controller sets the F9P up for itself (NAV-PVT at 10 Hz plus RTCM input on both UARTs,
saved to battery-backed RAM). Turn *Auto-configure* off if you'd rather set it up in u-center.

**Boom swing sensor → controller:** sensor signal → **10 kΩ → GPIO34**, plus **10 kΩ from GPIO34 to GND** and **100 nF from GPIO34
to GND**. The divider halves a 0–5 V signal to fit the ESP32's input and the 10 kΩ protects the pin if the wire touches 12 V.
Power the sensor from the fused 12 V (most industrial Hall sensors take 9–30 V) or from 3.3 V; 5 V-only sensors need their own supply.
Use shielded cable, shield grounded at the controller end. GPIO34 is an ADC1 pin, which keeps working with WiFi on (ADC2 pins don't).
Nothing connected reads 0 V and shows as a fault, so mount the sensor so the boom-straight reading sits mid-range.

All pins can be changed with build flags (`CAN_TX_PIN`, `GNSS_RX_PIN`, `SCL_CS2`, `SWING_ADC_PIN`, ...).

---

## Mounting

| What | Where | Tips |
|---|---|---|
| Antenna | Steel cab roof (magnet mount; the roof is a good ground plane) or a mast on the counterweight | **As far from the swing centre as possible** (heading quality depends on it). Keep it away from the raised boom; on the SWE35 that means left rear of the roof. |
| cab sensor | Inside the cab, rigid | With the antenna on the cab, the cab sensor should be in the cab too: both move together on the cab rubber mounts. |
| boom | Side of the boom, lower half | Under or beside the hose guard |
| stick box (ESP32) | Side of the stick, upper half | Holds the stick sensor plus the connectors for the remote sensors |
| guide-link sensor | On the guide link (pinned to the stick), behind a 6–10 mm steel guard | Just an SCL3300 board in a tiny potted box |
| tilt sensor | On the **tilting** part (tilt coupler or tilt bucket) | Needs a plug if it's on a bucket you swap |
| boom swing sensor | On the swing-bracket **kingpin**, shaft on the pin axis (or driven by a short arm and link) | Rotary angle sensor, 0–5 V out, 12 V or 3.3 V supply. Wire it to the controller (see Wiring). Set it up so the boom-straight reading is mid-range. |

Every sensor reads its angle against gravity, so it only has to be **bolted flat**. It doesn't have to sit on the pin or line up exactly;
calibration takes out the angle error. Pick the board axes on the tablet (Setup → Machine geometry): "axis along" points along the link away
from the machine, and "axis up" points to the link's top or cylinder side. Check it: raising the boom should make its angle go up.

**Measure the antenna position** from the swing centre (centre of the slew ring) in the house frame: forward/back, left/right, and the
height from the ground under the tracks up to the antenna's phase centre. For most survey antennas that's the base of the antenna plus about 5 cm.
Afterwards, *Tip on known elevation* trims out the vertical error.

---

## Flashing

Install [PlatformIO](https://platformio.org/) (the VS Code extension or the CLI), then:

```bash
cd firmware
pio run -e controller -t upload           # or controller_local_bno085 (BNO085 on the controller: cab gyro, + cab tilt if no cab node)
pio run -e node_c3 -t upload              # GradeNode PCB (one per link), over its USB pads
pio run -e node_scl3300 -t upload         # hand-wired ESP32 node (node_bno085 for BNO085 nodes)
pio device monitor                         # then set roles, e.g. on the stick box:
                                           #   role stick
                                           #   role2 bucket     (remote sensor on the guide link)
                                           #   role3 tilt       (remote sensor on the tilt bucket)
pio test -e native                         # unit tests for the math on your PC
```

Node serial commands (115200 baud): `show`, `role`/`role2`/`role3 <cab|boom|stick|bucket|tilt|none>`, `link <can|radio|both>`,
`ctrl <mac>`, `net <id>`, `tau <s>`, `stream`. With the board lying flat, chip side up, `show` should read z ≈ +1.

**Optional wireless node:** `link radio` sends over ESP-NOW instead of CAN, for example for a bucket you don't want to wire.
Then type `ctrl <MAC>`, using the controller's MAC from Setup → Network. The node will find the controller's WiFi channel by itself;
the controller's channel moves to the hotspot's channel.

**Updating nodes over CAN (no laptop at the boom):** once a node runs firmware v4 or newer (flashed once over USB), later
versions go out from the tablet. Build the node firmware (`pio run -e node_c3`), then on Setup → *Node firmware (over CAN)*
pick `firmware/.pio/build/node_c3/firmware.bin`, press **Load**, then **Update** on one node or **Update all CAN nodes**.
About a minute per node (≈14 kB/s at 250 kbit/s), one node at a time; that node's readings stop while it updates, so don't dig.
The controller keeps the file in its spare flash slot (its own firmware is untouched) and checks it is a node image; each node
checks again that it was built for its hardware (GradeNode, BNO085 box or SCL3300 box) and for its chip, checks every 448-byte
block and the whole-image CRC, and only then switches to the new firmware. If anything goes wrong (cable pulled, power lost)
the node keeps running its old firmware; just press Update again. A node answers on its slot-1 role (`show` prints it), so
the second and third sensors of a stick box are updated with the stick box. Wireless (radio) nodes still update over USB.

On the tablet: join WiFi **GradeControl** (password `excavate1`, change it under Setup → Network) and open **http://192.168.4.1**.

**NTRIP:** under Setup → Hotspot & NTRIP, enter your phone hotspot's name and password plus the caster, port, mountpoint, user and password.
Leave *Send position to caster* on (VRS networks need it). The top bar shows `NTRIP OK` and `RTK FIX` once it's working.

---

## Setup and calibration (2D and 3D)

Park on **flat, level concrete**.

1. **Geometry:** enter pin-to-pin lengths, the boom foot pin position, the bucket (pin → cutting edge centre, width), linkage dimensions
   if the bucket sensor is on the guide link, tilt-axis details for a tilt bucket, and the antenna position.
   Bucket and tilt values belong to the bucket selected under Setup → Buckets (see *Changing buckets*).
2. **Cab level:** *Machine is level: set cab level*.
3. **Boom → stick → bucket (→ guide link):** enter the height of both points above the floor (or a digital-level angle) and press *Calibrate*.
4. **Tilt zero:** put a level on the cutting edge, tilt it to 0, and press *Cutting edge is level: zero tilt*.
5. **Boom swing** (if fitted): under Machine geometry → Boom swing, turn the sensor on and enter where the kingpin is
   (forward of the swing centre, and left of the centre line if it's off-centre). Do the boom/stick/bucket calibration above
   with the boom swing straight. Then:
   - Boom straight: *Boom is straight: zero swing*.
   - Swing the boom well over (40–60°) and work out the angle: with the arm stretched out, mark the ground under the bucket pin
     with the boom straight and again with it swung. Measure the distance between the two marks (`d`) and from the kingpin to a mark (`r`).
     Angle = 2·asin(d / 2r). Press *Boom swung: set swing angle...* and enter it (+ = swung left).
   - Check: the live angles on Setup show `swing`; it should read 0 straight and go up when the boom swings left.
6. **Accuracy check:** touch one solid point in very different arm poses and press *Record* each time. A spread under about 2 cm is good.
7. **3D elevation:** with RTK fixed, put the tip on a point of known elevation and press *Tip on known elevation...*.
   That takes out the antenna height error and any datum offset between your base and the site.
8. **Heading:** swing the house about 90° once. The top bar goes from `HDG swing 40/70°` to `HDG 87°`.

## Daily use

**3D (RTK fixed):**
1. Put the tip on the grade stake or reference point and press **SET GRADE PT**, then set **Depth** (e.g. a stake reading "C 0.45" → 45 cm).
   Or tap the grade value and type the **grade elevation** directly.
2. Flat grade needs nothing else. You can track around freely; heading isn't even needed.
3. **Slope:** set the % with Slope −/+ and the direction with *Slope direction = arm now* (point the arm down the run).
   Or use **Line A–B**: touch the start of the run (A), then the end (B). That sets the direction and the slope from the two points.
4. Cross slope % and the slope direction in degrees can also be typed under Setup → Grade.

**2D (indoors or no GNSS):** the same as before. BENCH on the benchmark, Depth, Slope along the arm, and HOLD/RESUME to move the machine.
Set Mode to *2D only* under Setup → GNSS to stay in 2D.

### Changing buckets

Each bucket has a **profile**. A profile saves the tip length, edge width, linkage tip angle, all tilt settings, and the
bucket sensor's trim if that sensor sits on the bucket. The boom, stick, guide link, cab and antenna settings are shared.

**Add a bucket once:** put it on, then go to Setup → Buckets → *New bucket...* and name it (e.g. `Dig 600`, `Ditch 1200`, `Tilt 1000`).
The new profile starts as a copy of the current one. Enter its sizes under Machine geometry, press Save, then do the bucket
calibration (and *zero tilt* for a tilt bucket) with that bucket on. Setup saves and calibrations always go into the selected profile.

**Swap buckets:** tap the bucket chip in the top bar and pick the bucket that is on. The benchmark / grade point stays good
as long as the tracks don't move.

**Tilt bucket on the chain:** keep the guide-link node **last** on the CAN chain, with its 120 Ω jumper (JP1) bridged. The tilt bucket
node goes in between: stick → tilt bucket → guide link. To take the tilt bucket off, unplug it and plug the guide-link cable straight
into the stick cable. Use the same Deutsch pin order everywhere.
- Tilt sensor shows up on the bus for 1.5 s → the last used tilt profile is selected, with a message on the tablet.
- Tilt sensor gone for 3 s → the last used plain bucket is selected and the tablet asks *which bucket is on?* Tap the
  right one or confirm. If the tilt bucket is still on (loose plug), it switches back as soon as the sensor reports again.
- A bucket you pick by hand is never overridden while nothing changes on the bus.

**Display:** arrow down / red = above grade (take more). Arrow up / blue = below grade. Green = on grade.
Top-bar chips: mode (`3D`, `2D`, `2D HOLD`), the selected bucket (tap it to change buckets; yellow = please confirm), RTK status and satellites, NTRIP, heading.

---

## How the math works (short version)

- **Arm:** each sensor reports its gravity "up" vector. The link angle is `atan2(up·along, up·top)`, which covers the full ±180° with
  no Euler-angle problems when the stick swings past vertical. Height comes from `L·sin(angle)·cos(lean)`, so machine roll doesn't corrupt it.
- **Linkage:** the bucket angle comes from solving the four-bar (bucket pin, guide-link pivot, guide/H-link joint, H-link pin), using the
  assembly direction, which can never flip on a real machine.
- **Tilt:** the rotation about the tilt axis between the "up" vector the tilt sensor *should* see untilted and the one it *does* see.
- **3D elevation:** antenna elevation − (antenna height above the swing centre, rotated by cab pitch/roll) + bucket height from the arm.
  **No heading needed.**
- **Heading (one antenna):** `antenna = swing centre + R(heading)·(antenna offset)`. With the gyro's yaw this is linear in
  (centre, cos, sin), so a small least-squares fit over a swing gives the swing centre and heading, with machine tilt included.
  After that, every RTK fix measures heading directly and the gyro smooths it between fixes. If the antenna leaves the circle, the machine
  tracked: heading coasts on the gyro and re-learns on the next swing. In the simulation tests (1 cm RTK noise, 0.7 m lever arm) it locks
  after about 70° of swing to within about 0.3° and stays inside 1° while digging.
- **Heading accuracy needed:** a 1° heading error at 4 m reach puts the bucket about 7 cm off sideways. On flat grade that has **no effect on
  height**; on a 2% slope it's about 1.4 mm.
- **Boom swing (offset boom):** the arm chain is solved in its own plane, then turned about the kingpin (a vertical axis in the
  house frame) by the swing sensor's angle, with house pitch and roll included. The 2D "reach" is the horizontal distance from the
  swing centre to the tip, and "slope direction = arm now" uses where the arm points, not where the house points.
  On flat grade the swing has almost no effect on height (a few mm through machine roll), so the sensor is optional there.

All of this lives in `firmware/lib/GradeCore`: pure C++ with unit tests (`pio test -e native`).

## Repository layout

```
firmware/
  platformio.ini
  lib/GradeCore/      kinematics, bucket profiles, 2D/3D grade, swing heading, GNSS/UBX/GGA, CAN + radio formats,
                      node firmware update over CAN (pure C++, tested)
  lib/TiltSensors/    SCL3300 (multi-sensor SPI) and BNO085 drivers
  lib/CanLink/        ESP32 CAN (TWAI) wrapper
  src/node/           sensor node firmware (1-3 sensors, CAN or radio)
  src/controller/     controller: CAN, F9P link, NTRIP client, 2D/3D logic, WiFi, tablet web UI
  test/               unit tests
hardware/node-pcb/    GradeNode PCB: KiCad schematic + layout, gerbers, BOM/CPL, generator scripts
hardware/cab-pcb/     GradeCab carrier (DevKitC + simpleRTK2B + CAN): KiCad files, gerbers, BOM/CPL
```
