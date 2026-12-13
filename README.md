# Excavator Grade Control

DIY 2D grade control for a mini excavator (built around a Sunward SWE35UF): gravity sensors on the
cab, boom, stick, bucket and an optional **tilt / wrist bucket**. An ESP32 in the cab works out where
the cutting edge is and shows cut/fill on a tablet, like a commercial 2D system. No internet needed.

```
 [cab node]  [boom node]  [stick node]  [bucket node]  [tilt node]      ESP32 + BNO085 or SCL3300 each
      \           |            |             |             /
       `----------+--- ESP-NOW (wireless) ---+------------'
                              |
                     [cab controller ESP32]  ---- WiFi AP "GradeControl" ----> tablet browser
                                                                               http://192.168.4.1
```

**What it does now (v1, 2D):**
- Live cutting-edge height with cut/fill against a benchmark, target depth and slope (% along the arm)
- A light bar and tones (fast high beeps = above grade, steady tone = on grade, low beeps = below), like a laser receiver
- **Tilt bucket:** shows left/right corner heights, tilt angle and cutting-edge cross slope
- Bucket sensor either **on the bucket/coupler** or **on the guide link** (better protected; the bucket angle comes from solving the linkage)
- Bench transfer (hold a point, move the machine, re-touch it, resume)
- Calibration from the tablet using a tape measure or a digital level, plus a touch-point accuracy check
- Machine pitch and roll compensation, side-slope lean, and no Euler-angle problems when the stick goes past vertical

**Planned:** 3D with RTK (reuse the AgOpenGPS base, dual antenna for heading), design surfaces, and a rotation sensor for a tiltrotator.

---

## Hardware

| Qty | Part | Notes |
|---|---|---|
| 5–6 | ESP32 dev board (ESP32-WROOM, e.g. DevKitC) | One per sensor node plus one for the cab controller |
| 4–5 | **SCL3300** inclinometer breakout (recommended for boom/stick/bucket) **or** BNO085 | See the sensor notes below |
| 1 | BNO085 (cab) | Or put it on the controller board itself (`controller_local_bno085`) |
| — | IP67 enclosures, 12 V→5 V buck converters, M12 or Deutsch connectors | Run power along the hydraulic hose routing |
| 1 | 18650 cell + TP4056 charger + 5 V boost (bucket/tilt node) | Only if you want that node to have no wires |
| 1 | Tablet (Android or iPad) with a RAM mount | Any browser works |

### Which sensor?
- **BNO085:** good fused gravity vector with a gyro, but only about 0.3–1° absolute accuracy, and it drifts with temperature.
  An error of 0.5° on a 2 m boom is about 17 mm, so expect **±2–5 cm** total. That's fine for getting the system working.
- **SCL3300:** an industrial inclinometer, about 0.01–0.05° and stable over temperature, so expect **about ±1 cm**.
  Use these on the boom, stick and bucket for real grade work.
- Both drivers send the same data, so you can swap sensors without changing any settings except calibration.

### Wiring
**BNO085 (I2C):** SDA → GPIO21, SCL → GPIO22, 3V3, GND. Address 0x4A or 0x4B, detected automatically.
**SCL3300 (SPI):** SCK → GPIO18, MISO → GPIO19, MOSI → GPIO23, CS → GPIO5, 3V3, GND.
**Battery monitor (optional):** a divider into GPIO34. Build with `-DBATTERY_ADC_PIN=34 -DBATTERY_DIVIDER=2.0`.
You can change the pins with build flags (`BNO_SDA`, `BNO_SCL`, `SCL_CS`, ...).

---

## Mounting the sensors

The sensors measure their angle against gravity, so a node only needs to be **bolted flat** to its link.
It doesn't need to be on the pin, and it doesn't need to line up exactly; calibration removes the angle error.

| Node | Where | Tips |
|---|---|---|
| cab | Upper structure, inside the cab or under a cover | Rigid mount. Not on the seat or the cab's rubber mounts if you can avoid it. |
| boom | Side of the boom, lower half, beside or under the hose guard | Keep it clear of the cylinder's path. |
| stick | Side of the stick, upper half | Route the cable alongside the stick hoses. |
| bucket | **Recommended:** the guide link (the link pinned to the stick), behind a 6–10 mm steel guard. Or on the coupler. | Guide-link mounting means bucket swaps don't matter; enter the bucket dimensions for each bucket. |
| tilt | On the **tilting part** of the tilt bucket or tilt coupler | Must tilt with the bucket. The `bucket` node must be on a part that does **not** tilt (the guide link or the coupler base). |

Vibration: use rubber-isolated enclosures or a strip of VHB under the board, and keep the board itself rigid inside the box.

**Axis setup (done on the tablet):** for each node, pick which board axis (+X, -Y, ...) points **along the link away from the machine**,
and which points to the **top / cylinder side** of the link. The axes are printed on the breakout boards. Check it on the Setup page:
raising the boom should make the boom angle go up, and curling the bucket in should make the bucket angle go down.

---

## Flashing

Install [PlatformIO](https://platformio.org/) (the VS Code extension or the CLI), then:

```bash
cd firmware
pio run -e node_scl3300 -t upload        # or node_bno085
pio device monitor                        # then type:  role boom   (cab|boom|stick|bucket|tilt)
pio run -e controller -t upload           # or controller_local_bno085 if the controller carries the cab IMU
pio test -e native                        # kinematics unit tests on your PC
```

Node serial commands (115200 baud): `show`, `role <name>`, `net <id>`, `chan <1-13>`, `tau <s>`, `stream`.
The node's net id and channel must match the controller's (defaults: net 1, channel 6).
With the board lying flat, chip side up, `show` should read z ≈ +1. If a BNO085 reads z ≈ -1, build with `-DBNO_GRAVITY_SIGN=-1`.

On the tablet, join WiFi **GradeControl** (password `excavate1`; change it under Setup → Network), then open **http://192.168.4.1**.
Add it to the home screen to get a full-screen app.

---

## Setup and calibration

Park on **flat, level concrete**.

1. **Measure the geometry** (pin centre to pin centre) and enter it under Setup → Machine geometry:
   - Boom foot pin: how far ahead of the swing centre it is, and its height above the track bottom
   - Boom foot pin → stick pin, and stick pin → bucket pin
   - Bucket pin → centre of the cutting edge, and the cutting edge width
   - Linkage mode only: guide-link pivot position on the stick (relative to the bucket pin), guide link length, H-link length,
     bucket pin → H-link pin, and the angle between the "bucket pin → H-link pin" line and the "bucket pin → cutting edge" line
   - Tilt bucket: the tilt axis angle compared with the pin→edge line (often about 0–15°), and where the tilt axis crosses it
2. **Cab level:** with the machine level, press *Machine is level: set cab level*.
3. **Boom, stick, bucket (and guide link):** for each one, enter the height of both points above the floor, or an angle from a digital level,
   and press *Calibrate*. Go in order: boom, then stick, then bucket.
4. **Tilt zero:** tilt the bucket until a level on the cutting edge reads 0, then press *Cutting edge is level: zero tilt*.
5. **Check it:** use *Accuracy check*. Touch one solid point with the arm in very different poses. A spread under about 2 cm is good.
   A big spread that gets worse with reach usually means a wrong length; a constant angle error points to a trim.

## Daily use

1. Put the bucket tip (centre of the edge, or the corner you chose under *Measure from*) on the benchmark or a grade stake, and press **BENCH**.
2. Set **Depth**: how far grade is below the benchmark (e.g. the stake says "C 0.45" → 45 cm). Tap the value to type it in.
3. Set **Slope** if needed: % along the direction the arm is pointing; + means the grade rises as you reach out.
4. Dig. Arrow down / red = above grade (take more). Arrow up / blue = below grade. Green = on grade (within ± tolerance).
5. **Moving the machine:** put the tip on a solid point you can reach from the new spot (a rock, a stake top), press **HOLD**.
   Move, touch the same point, press **RESUME**. For slope work, move straight back along the same line.

---

## How the math works (short version)

Each node reports its gravity "up" vector. The controller reads each link's in-plane angle as `atan2(up·along, up·top)`:
it covers the full ±180°, so nothing breaks when the stick swings past vertical. The height of each link is `L·sin(angle)·cos(lean)`,
which is the same as `L·sin(true elevation)`, so machine roll and the boom swing (offset) don't corrupt the height.
The cab sensor tells you how far the boom foot pin rises or falls when the machine pitches or rolls.

- **Linkage mode:** the bucket angle comes from solving the four-bar linkage (bucket pin, guide-link pivot, guide/H-link joint, H-link pin)
  for the measured guide-link angle.
- **Tilt bucket:** the tilt angle is the rotation about the tilt axis between the "up" vector the tilt sensor *should* see untilted and the one it *does* see.
  The corners are then rotated about the tilt axis. When the tilt axis points nearly straight up or down, gravity can't show the tilt;
  the display then keeps the last good value and marks it "(hold)".

All of this is in `firmware/lib/GradeCore`: pure C++ with unit tests that simulate odd sensor mountings, side slopes, machine pitch,
the full linkage sweep and a tilting bucket.

## Repository layout

```
firmware/
  platformio.ini
  lib/GradeCore/      kinematics, grade logic, radio packet format (no Arduino, unit tested)
  lib/TiltSensors/    BNO085 and SCL3300 drivers
  src/node/           sensor node firmware
  src/controller/     cab controller: ESP-NOW receiver, solver, WiFi AP, web UI
  test/               unit tests (pio test -e native)
```
