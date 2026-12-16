#include "Kinematics.h"

namespace grade {

Vec3 axisVector(int code) {
  switch (code) {
    case AX_PX: return {1, 0, 0};
    case AX_NX: return {-1, 0, 0};
    case AX_PY: return {0, 1, 0};
    case AX_NY: return {0, -1, 0};
    case AX_PZ: return {0, 0, 1};
    case AX_NZ: return {0, 0, -1};
    default: return {0, 0, 0};
  }
}

static bool mountAxes(const Mount& m, Vec3& a, Vec3& b, Vec3& c) {
  a = axisVector(m.along);
  b = axisVector(m.up);
  if (a.norm() < 0.5f || b.norm() < 0.5f) return false;
  if (fabsf(a.dot(b)) > 0.5f) return false;  // parallel axes
  c = a.cross(b);
  return true;
}

bool remap(const Vec3& raw, const Mount& m, Vec3& out) {
  Vec3 a, b, c;
  if (!mountAxes(m, a, b, c)) return false;
  out = Vec3(raw.dot(a), raw.dot(b), raw.dot(c)).normalized();
  return out.norm() > 0.5f;
}

Vec3 unmap(const Vec3& abc, const Mount& m) {
  Vec3 a, b, c;
  if (!mountAxes(m, a, b, c)) return {};
  return a * abc.x + b * abc.y + c * abc.z;
}

float inPlaneAngle(const Vec3& abc) { return atan2f(abc.x, abc.y); }

// 2D helpers for the arm plane (u = horizontal along arm, v = in-plane up)
struct P2 {
  float u, v;
};
static P2 dir2(float a) { return {cosf(a), sinf(a)}; }

bool linkageBucketAngle(const Geometry& g, float stickRad, float guideRad, float& outTipRad) {
  // Local 2D, origin at bucket pin A.
  P2 s = dir2(stickRad);
  P2 n = {-s.v, s.u};
  P2 B = {g.linkBx * s.u + g.linkBy * n.u, g.linkBx * s.v + g.linkBy * n.v};
  P2 gd = dir2(guideRad);
  P2 C = {B.u + g.guideLen * gd.u, B.v + g.guideLen * gd.v};

  float d = sqrtf(C.u * C.u + C.v * C.v);
  float r1 = g.adLen, r2 = g.hLinkLen;
  if (d < 1e-6f || d > r1 + r2 || d < fabsf(r1 - r2)) return false;
  float a = (r1 * r1 - r2 * r2 + d * d) / (2 * d);
  float h = sqrtf(fmaxf(r1 * r1 - a * a, 0.0f));
  P2 e = {C.u / d, C.v / d};
  P2 mid = {a * e.u, a * e.v};
  P2 D1 = {mid.u - h * e.v, mid.v + h * e.u};
  P2 D2 = {mid.u + h * e.v, mid.v - h * e.u};

  // The assembly orientation of the four-bar never changes while it moves
  // (the cylinder can't push it through the toggle point), so pick the
  // solution with the configured sign of cross(A->C, A->D).
  float side1 = C.u * D1.v - C.v * D1.u;
  P2 D = ((side1 < 0) == (g.linkBranch < 0)) ? D1 : D2;

  outTipRad = wrapPi(atan2f(D.v, D.u) + g.tipFromADDeg * kDeg);
  return true;
}

static bool linkAngle(const Geometry&, const SensorSet& s, Role r, const Mount& m, float& rad, Vec3* abcOut = nullptr) {
  if (!s.have[r]) return false;
  Vec3 abc;
  if (!remap(s.up[r], m, abc)) return false;
  rad = wrapPi(inPlaneAngle(abc) + m.offsetDeg * kDeg);
  if (abcOut) *abcOut = abc;
  return true;
}

Solution solve(const Geometry& g, const SensorSet& s, float prevTiltDeg) {
  Solution out;

  // ---- Upper structure -> boom foot pin height ---------------------------
  if (g.cabEnabled) {
    if (!s.have[ROLE_CAB]) { out.error = "cab sensor missing"; return out; }
    Vec3 u;
    if (!remap(s.up[ROLE_CAB], g.cabMount, u)) { out.error = "cab mount invalid"; return out; }
    // Remove mounting error: rotate the level reference onto (0,1,0).
    Vec3 ref = g.cabLevelRef.normalized();
    Vec3 target(0, 1, 0);
    Vec3 k = ref.cross(target);
    float sn = k.norm();
    if (sn > 1e-6f) u = rotateAbout(u, k * (1.0f / sn), atan2f(sn, ref.dot(target)));
    out.cabValid = true;
    out.cabUp = u;
    out.pitchDeg = asinf(clampf(u.x, -1, 1)) * kRad;  // + = nose up
    out.rollDeg = asinf(clampf(u.z, -1, 1)) * kRad;   // + = right side up
  }

  // ---- Boom swing: where the arm plane sits in the level house frame -------
  float phi = 0;
  if (g.swingEnabled) {
    if (!s.have[ROLE_SWING]) { out.error = "boom swing sensor missing"; return out; }
    phi = swingAngleRad(g, s.up[ROLE_SWING].x);
  }
  out.swingDeg = phi * kRad;
  const Vec3 upH = out.cabUp;  // (0,1,0) without a cab sensor
  float cphi = cosf(phi), sphi = sinf(phi);
  float kx = g.swingPivotFwd, ky = g.swingPivotLeft;
  // boom foot pin turns about the kingpin (house frame, forward/left)
  float fx = kx + cphi * (g.footFwd - kx) + sphi * ky;
  float fy = ky + sphi * (g.footFwd - kx) - cphi * ky;
  out.foot = bodyToLevel(upH, fx, fy, g.footUp);
  // pin axis (points right when the boom is straight) -> horizontal arm direction
  Vec3 pinR = bodyToLevel(upH, sphi, -cphi, 0);
  float psi = atan2f(pinR.x, -pinR.y);
  out.armYaw = psi;
  const float cpsi = cosf(psi), spsi = sinf(psi);
  auto toHouse = [&](const Vec3& v) { return Vec3(cpsi * v.x - spsi * v.y, spsi * v.x + cpsi * v.y, v.z); };

  // ---- Boom / stick -------------------------------------------------------
  float aBoom, aStick;
  Vec3 boomAbc;
  if (!linkAngle(g, s, ROLE_BOOM, g.boomMount, aBoom, &boomAbc)) { out.error = "boom sensor missing"; return out; }
  if (!linkAngle(g, s, ROLE_STICK, g.stickMount, aStick)) { out.error = "stick sensor missing"; return out; }
  float beta = asinf(clampf(boomAbc.z, -1, 1));
  out.leanDeg = beta * kRad;
  out.boomDeg = aBoom * kRad;
  out.stickDeg = aStick * kRad;

  // ---- Bucket ---------------------------------------------------------------
  float aTip;
  if (g.bucketMode == BUCKET_LINKAGE) {
    float aGuide;
    if (!linkAngle(g, s, ROLE_BUCKET, g.bucketMount, aGuide)) { out.error = "bucket (guide link) sensor missing"; return out; }
    out.guideDeg = aGuide * kRad;
    if (!linkageBucketAngle(g, aStick, aGuide, aTip)) { out.error = "linkage geometry does not close - check dimensions"; return out; }
  } else {
    if (!linkAngle(g, s, ROLE_BUCKET, g.bucketMount, aTip)) { out.error = "bucket sensor missing"; return out; }
  }
  out.bucketDeg = aTip * kRad;

  // ---- Positions in the arm plane ------------------------------------------
  const Vec3 X(1, 0, 0);
  const Vec3 q(0, sinf(beta), cosf(beta));          // in-plane "up"
  const Vec3 cR(0, -cosf(beta), sinf(beta));        // pin axis, machine right
  auto planeDir = [&](float a) { return X * cosf(a) + q * sinf(a); };

  // Chain in the arm plane, origin at the boom foot pin.
  const Vec3 foot(0, 0, 0);
  Vec3 stickPin = foot + planeDir(aBoom) * g.boomLen;
  Vec3 bucketPin = stickPin + planeDir(aStick) * g.stickLen;
  Vec3 tip0 = bucketPin + planeDir(aTip) * g.bucketTipLen;
  Vec3 edge = cR;  // cutting edge direction (left -> right)

  // ---- Tilt / wrist ---------------------------------------------------------
  Vec3 tip = tip0;
  if (g.tiltEnabled) {
    if (!s.have[ROLE_TILT]) { out.error = "tilt sensor missing"; return out; }
    Vec3 m;
    if (!remap(s.up[ROLE_TILT], g.tiltMount, m)) { out.error = "tilt mount invalid"; return out; }
    float aT = aTip + g.tiltAxisDeg * kDeg;
    Vec3 t = planeDir(aT);
    Vec3 qt = X * -sinf(aT) + q * cosf(aT);
    // Expected "up" (q_t, c components) if the bucket were not tilted.
    float eq = cosf(aT) * cosf(beta);
    float ec = sinf(beta);
    float tilt;
    out.tiltValid = hypotf(eq, ec) > 0.25f && hypotf(m.y, m.z) > 0.25f;
    if (out.tiltValid) {
      tilt = wrapPi(atan2f(ec, eq) - atan2f(m.z, m.y) + g.tiltZeroDeg * kDeg);
    } else {
      tilt = prevTiltDeg * kDeg;  // tilt axis near vertical: hold last good value
    }
    out.tiltDeg = tilt * kRad;
    edge = cR * cosf(tilt) - qt * sinf(tilt);
    Vec3 pivot = bucketPin + t * g.tiltPivotAlong + qt * g.tiltPivotPerp;
    tip = pivot + rotateAbout(tip0 - pivot, t, tilt);
  }

  // Side view (arm plane, from the swing centre) for the tablet drawing.
  float footAlong = out.foot.x * cpsi + out.foot.y * spsi;
  const Vec3* sv[4] = {&foot, &stickPin, &bucketPin, &tip};
  out.side[0][0] = 0;
  out.side[0][1] = 0;
  for (int i = 0; i < 4; i++) {
    out.side[i + 1][0] = footAlong + sv[i]->x;
    out.side[i + 1][1] = out.foot.z + sv[i]->z;
  }

  // Arm plane -> level house frame.
  out.stickPin = out.foot + toHouse(stickPin);
  out.bucketPin = out.foot + toHouse(bucketPin);
  out.tip = out.foot + toHouse(tip);
  edge = toHouse(edge);
  Vec3 half = edge * (g.bucketWidth * 0.5f);
  out.tipRight = out.tip + half;
  out.tipLeft = out.tip - half;
  float horiz = hypotf(edge.x, edge.y);
  out.edgeSlopePct = horiz > 1e-6f ? -edge.z / horiz * 100.0f : 0;
  out.reach = hypotf(out.tip.x, out.tip.y);
  out.valid = true;
  return out;
}

Vec3 bodyToLevel(const Vec3& upIn, float fwd, float left, float up) {
  // Basis in house (forward, up, right) coordinates.
  Vec3 u = upIn.normalized();
  if (u.norm() < 0.5f) u = Vec3(0, 1, 0);
  Vec3 fh = (Vec3(1, 0, 0) - u * u.x).normalized();  // forward, made horizontal
  Vec3 lh = u.cross(fh);                              // left, horizontal
  Vec3 p(fwd, up, -left);
  return Vec3(p.dot(fh), p.dot(lh), p.dot(u));
}

bool calibrateLink(Geometry& g, const SensorSet& s, Role link, float measuredDeg) {
  Mount* m = nullptr;
  if (link == ROLE_BOOM) m = &g.boomMount;
  else if (link == ROLE_STICK) m = &g.stickMount;
  else if (link == ROLE_BUCKET) m = &g.bucketMount;
  else return false;
  if (!s.have[link]) return false;

  if (link == ROLE_BUCKET && g.bucketMode == BUCKET_LINKAGE) {
    // Bucket angle comes out of the linkage: trim the A->D to tip angle.
    float aStick, aGuide, aTip;
    if (!linkAngle(g, s, ROLE_STICK, g.stickMount, aStick)) return false;
    if (!linkAngle(g, s, ROLE_BUCKET, g.bucketMount, aGuide)) return false;
    if (!linkageBucketAngle(g, aStick, aGuide, aTip)) return false;
    g.tipFromADDeg = wrapPi((g.tipFromADDeg + measuredDeg) * kDeg - aTip) * kRad;
    return true;
  }
  Vec3 abc;
  if (!remap(s.up[link], *m, abc)) return false;
  m->offsetDeg = wrapPi(measuredDeg * kDeg - inPlaneAngle(abc)) * kRad;
  return true;
}

bool calibrateGuide(Geometry& g, const SensorSet& s, float measuredDeg) {
  if (!s.have[ROLE_BUCKET]) return false;
  Vec3 abc;
  if (!remap(s.up[ROLE_BUCKET], g.bucketMount, abc)) return false;
  g.bucketMount.offsetDeg = wrapPi(measuredDeg * kDeg - inPlaneAngle(abc)) * kRad;
  return true;
}

bool calibrateCabLevel(Geometry& g, const SensorSet& s) {
  if (!s.have[ROLE_CAB]) return false;
  Vec3 u;
  if (!remap(s.up[ROLE_CAB], g.cabMount, u)) return false;
  g.cabLevelRef = u;
  return true;
}

float swingAngleRad(const Geometry& g, float volts) {
  return wrapPi((volts - g.swingZeroV) * g.swingDegPerV * kDeg);
}

bool calibrateSwing(Geometry& g, const SensorSet& s, float deg) {
  if (!s.have[ROLE_SWING]) return false;
  float v = s.up[ROLE_SWING].x;
  if (deg == 0) {
    g.swingZeroV = v;
    return true;
  }
  float dv = v - g.swingZeroV;
  if (fabsf(dv) < 0.02f || fabsf(deg) < 5) return false;  // not swung far enough to tell
  g.swingDegPerV = deg / dv;
  return true;
}

bool calibrateTiltZero(Geometry& g, const SensorSet& s) {
  Geometry tmp = g;
  tmp.tiltZeroDeg = 0;
  tmp.tiltEnabled = true;
  Solution sol = solve(tmp, s);
  if (!sol.valid || !sol.tiltValid) return false;
  g.tiltZeroDeg = -sol.tiltDeg;
  return true;
}

}  // namespace grade
