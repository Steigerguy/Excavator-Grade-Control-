// Excavator arm kinematics from gravity-referenced link sensors.
//
// Pure C++ (no Arduino) so it can be unit tested on a PC:  pio test -e native
//
// ---------------------------------------------------------------------------
// FRAMES
//   World (results): origin = ground under the swing centre, Z up (true vertical),
//          X = house forward made horizontal, Y = left (the "level house frame").
//   Arm plane: the vertical-ish plane the boom/stick/bucket move in. If the
//          machine sits on a side slope the plane leans by `lean` (beta).
//          The chain is solved in the arm plane (u = horizontal along the arm),
//          then turned into the house frame. With a swing boom the plane turns
//          about the swing-bracket kingpin by the boom swing angle (ROLE_SWING
//          sensor); without one, the boom is assumed straight ahead.
//   Link frame (per sensor, after axis remap):
//          a = along the link, pin-to-pin, pointing away from the machine
//          b = perpendicular to a, in the arm plane, the "top" side
//          c = a x b  (parallel to the pins, points to machine RIGHT)
//
// Each link sensor gives the measured "up" vector u in its own frame. The
// link's in-plane angle (above horizontal, full +/-180 range, no Euler
// singularities) is  alpha = atan2(u.a, u.b)  and the plane lean is
// beta = asin(u.c).  Height change of a link of length L is
// L * sin(alpha) * cos(beta), which equals L * sin(true elevation), so machine
// roll does not corrupt height.
// ---------------------------------------------------------------------------
#pragma once
#include "Vec3.h"
#include "Protocol.h"

namespace grade {

// Sensor axis codes: +/-1 = X, +/-2 = Y, +/-3 = Z
enum AxisCode : int8_t { AX_PX = 1, AX_NX = -1, AX_PY = 2, AX_NY = -2, AX_PZ = 3, AX_NZ = -3 };

Vec3 axisVector(int code);

// How a sensor board is bolted on.
struct Mount {
  int8_t along = AX_PX;  // sensor axis pointing along the link (away from the machine)
  int8_t up = AX_PZ;     // sensor axis pointing to the link's top side (perpendicular to along, in arm plane)
  float offsetDeg = 0;   // added to the measured in-plane angle (calibration trim)
};

// Remap a raw sensor-frame vector into (a, b, c) link components.
// Returns false if the mount is impossible (along parallel to up).
bool remap(const Vec3& raw, const Mount& m, Vec3& out);

// Inverse of remap (used by tests / simulators).
Vec3 unmap(const Vec3& abc, const Mount& m);

enum BucketMode : int8_t {
  BUCKET_DIRECT = 0,   // sensor on the bucket or on the coupler (moves with the bucket)
  BUCKET_LINKAGE = 1,  // sensor on the guide link (the link pinned to the stick)
};

struct Geometry {
  // --- Machine ---------------------------------------------------------
  // Boom foot pin relative to ground under the swing centre, in the upper
  // structure frame (forward, up). Measure with a tape.
  float footFwd = 0.30f;
  float footUp = 0.95f;
  bool cabEnabled = true;
  Mount cabMount;               // along = machine forward, up = machine up
  Vec3 cabLevelRef{0, 1, 0};    // remapped cab "up" (a,b,c) captured on level ground (set by calibration)

  // --- Boom swing (offset boom on mini excavators) ------------------------
  // The swing bracket turns about the kingpin, a (house-)vertical axis in
  // front of the swing centre. footFwd/footUp above are with the boom straight.
  bool swingEnabled = false;
  float swingPivotFwd = 0.15f;  // kingpin ahead of swing centre (house frame)
  float swingPivotLeft = 0.0f;  // kingpin left of the house centre line
  float swingZeroV = 2.5f;      // sensor volts with the boom straight (calibration)
  float swingDegPerV = 72.0f;   // degrees per volt, + = boom swings LEFT (calibration / sensor data)

  // --- Boom / stick (pin-to-pin) ----------------------------------------
  float boomLen = 2.00f;   // boom foot pin -> boom/stick pin
  Mount boomMount;
  float stickLen = 1.30f;  // boom/stick pin -> bucket pin
  Mount stickMount;

  // --- Bucket -----------------------------------------------------------
  int8_t bucketMode = BUCKET_DIRECT;
  Mount bucketMount;          // direct: sensor on bucket; linkage: sensor on guide link
  float bucketTipLen = 0.70f; // bucket pin -> centre of cutting edge
  // Linkage geometry (2D, in stick frame, origin at bucket pin A):
  //   x along stick (towards bucket pin), y towards the bucket-cylinder side.
  float linkBx = -0.28f;      // guide-link pivot B on the stick
  float linkBy = 0.06f;
  float guideLen = 0.32f;     // B -> C   (guide link, the one the sensor sits on)
  float hLinkLen = 0.30f;     // C -> D   (H-link / dogbone to bucket)
  float adLen = 0.26f;        // A -> D   (bucket pin to H-link pin on bucket)
  float tipFromADDeg = 120.0f;// angle from A->D to A->tip (ccw positive)
  // Which way the four-bar is assembled: sign of cross(A->C, A->D) in the
  // stick frame. -1 fits normal excavator linkages (links on the cylinder
  // side, linkBy > 0). Flip to +1 only if the bucket angle reads mirrored.
  int8_t linkBranch = -1;

  // --- Tilt ("wrist") bucket / tilt coupler --------------------------------
  bool tiltEnabled = false;
  Mount tiltMount;            // along = tilt axis direction, up = perpendicular in arm plane when untilted
  float tiltZeroDeg = 0;      // set by "zero tilt" calibration
  float tiltAxisDeg = 0;      // tilt axis angle relative to the A->tip line
  float tiltPivotAlong = 0;   // tilt axis passes through A + along*t + perp*n
  float tiltPivotPerp = 0;

  float bucketWidth = 0.60f;  // cutting edge width (for corner heights)
};

struct SensorSet {
  bool have[ROLE_COUNT] = {};
  Vec3 up[ROLE_COUNT];        // raw sensor-frame up vectors (ROLE_SWING: x = volts)
};

struct Solution {
  bool valid = false;
  const char* error = "";

  float pitchDeg = 0, rollDeg = 0;  // machine (from cab sensor)
  bool cabValid = false;            // cab sensor used
  Vec3 cabUp{0, 1, 0};              // level-corrected "up" in house frame (forward, up, right)
  float leanDeg = 0;                // arm plane lean
  float swingDeg = 0;               // boom swing, + = left (0 without a swing sensor)
  float armYaw = 0;                 // rad, arm direction vs house forward (level frame, + = left)
  float boomDeg = 0, stickDeg = 0;  // in-plane, above horizontal
  float bucketDeg = 0;              // A->tip line, in-plane, above horizontal
  float guideDeg = 0;               // guide link angle (linkage mode)
  float tiltDeg = 0;                // + = right corner down
  bool tiltValid = false;           // false if tilt axis near vertical (unobservable)
  float edgeSlopePct = 0;           // cutting-edge cross slope, + = right side lower

  Vec3 foot, stickPin, bucketPin, tip, tipLeft, tipRight;  // world, metres
  float reach = 0;                  // horizontal distance swing centre -> tip
  float side[5][2];                 // side view in the arm plane (along, up): centre, foot, stick pin, bucket pin, tip
};

// A point fixed on the house (forward, left, up from ground under the swing
// centre) expressed in the LEVEL house frame (forward-horizontal, left-horizontal, up),
// given the house "up" vector (forward, up, right) from the cab sensor.
Vec3 bodyToLevel(const Vec3& cabUp, float fwd, float left, float up);

// Solve the full chain. `prevTiltDeg` lets tilt hold its last value when unobservable.
Solution solve(const Geometry& g, const SensorSet& s, float prevTiltDeg = 0);


// Helpers for calibration: compute the trim that makes the current reading
// equal to `measuredDeg`.  Returns false if the sensor is missing.
bool calibrateLink(Geometry& g, const SensorSet& s, Role link, float measuredDeg);
bool calibrateGuide(Geometry& g, const SensorSet& s, float measuredDeg);
bool calibrateCabLevel(Geometry& g, const SensorSet& s);
bool calibrateTiltZero(Geometry& g, const SensorSet& s);
// Boom swing: deg == 0 -> "boom is straight" (sets the zero volts);
// otherwise the boom is swung by deg (+ = left) and the scale is set.
bool calibrateSwing(Geometry& g, const SensorSet& s, float deg);
float swingAngleRad(const Geometry& g, float volts);

// Plane helpers (exposed for tests)
float inPlaneAngle(const Vec3& abc);   // radians
bool linkageBucketAngle(const Geometry& g, float stickRad, float guideRad, float& outTipRad);

}  // namespace grade
