// 3D grade: cutting edge in site coordinates from one RTK antenna on the house,
// and a design plane (point + depth + slope along an azimuth + cross slope).
#pragma once
#include "Kinematics.h"
#include "Grade.h"
#include "Gnss.h"

namespace grade {

enum GradeMode : int8_t { MODE_AUTO = 0, MODE_2D = 1, MODE_3D = 2 };

struct Settings3D {
  // Antenna phase centre relative to the ground under the swing centre,
  // in the house frame: forward, left, up (m).
  float antFwd = 0.20f, antLeft = 0.45f, antUp = 2.45f;
  float elevTrim = 0;        // added to elevations (set by "tip on known elevation")
  int8_t mode = MODE_AUTO;
  bool allowFloat = false;   // use RTK float for 3D (not recommended)
  int8_t heightRef = 0;      // 0 = MSL (geoid), 1 = ellipsoid
  float azDeg = 0;           // design slope direction, degrees from north, clockwise
  float crossPct = 0;        // cross slope, + rises to the right of azDeg
};

// Design reference point (set with BENCH in 3D); grade = elev0 - depth there.
struct Design3D {
  bool set = false;
  double lat0 = 0, lon0 = 0;
  float elev0 = 0;
  // two-point line helper
  bool ptASet = false;
  double latA = 0, lonA = 0;
  float elevA = 0;
};

struct AntennaFix {
  bool ok = false;
  float e = 0, n = 0, elev = 0;  // local frame (m), elevation incl. chosen height ref
};

struct Pose3D {
  bool ok = false;
  bool horizOk = false;            // heading known -> tip E/N real
  float tipE = 0, tipN = 0, tipElev = 0;
  float leftE = 0, leftN = 0, leftElev = 0;
  float rightE = 0, rightN = 0, rightElev = 0;
  float centerE = 0, centerN = 0;  // swing centre
  float antHx = 0, antHy = 0;      // antenna offset from swing centre, level house frame
  float heading = 0;               // house forward, math rad
  float reachDir = 0;              // swing centre -> tip, math rad (the 2D "reach" direction)
};

inline Pose3D computePose3D(const Solution& sol, const Settings3D& s, const AntennaFix& a, bool headingOk,
                            float heading) {
  Pose3D p;
  if (!sol.valid || !a.ok) return p;
  Vec3 up = sol.cabValid ? sol.cabUp : Vec3(0, 1, 0);
  Vec3 ant = bodyToLevel(up, s.antFwd, s.antLeft, s.antUp);
  p.antHx = ant.x;
  p.antHy = ant.y;
  p.horizOk = headingOk;
  p.heading = heading;
  p.reachDir = heading + (hypotf(sol.tip.x, sol.tip.y) > 0.3f ? atan2f(sol.tip.y, sol.tip.x) : sol.armYaw);
  float c = cosf(heading), sn = sinf(heading);
  auto place = [&](const Vec3& P, float& e, float& n, float& elev) {
    Vec3 d = P - ant;
    elev = a.elev + s.elevTrim + d.z;
    if (headingOk) {
      e = a.e + c * d.x - sn * d.y;
      n = a.n + sn * d.x + c * d.y;
    } else {
      e = a.e;
      n = a.n;
    }
  };
  place(sol.tip, p.tipE, p.tipN, p.tipElev);
  place(sol.tipLeft, p.leftE, p.leftN, p.leftElev);
  place(sol.tipRight, p.rightE, p.rightN, p.rightElev);
  float dummy;
  place(Vec3(0, 0, 0), p.centerE, p.centerN, dummy);
  p.ok = true;
  return p;
}

inline float designElevAt(const Design3D& d, const LocalFrame& f, const Settings3D& s, const GradeSettings& g,
                          float e, float n) {
  float e0, n0;
  f.toEN(d.lat0, d.lon0, e0, n0);
  float az = s.azDeg * kDeg;
  float de = e - e0, dn = n - n0;
  float along = de * sinf(az) + dn * cosf(az);
  float across = de * cosf(az) - dn * sinf(az);  // + = right of the slope direction
  return d.elev0 - g.depth + g.slopePct / 100.0f * along + s.crossPct / 100.0f * across;
}

inline GradeReadout computeGrade3D(const Pose3D& p, const Design3D& d, const LocalFrame& f, const Settings3D& s,
                                   const GradeSettings& g) {
  GradeReadout r;
  r.is3D = true;
  if (!p.ok) return r;
  float e = p.tipE, n = p.tipN, el = p.tipElev;
  switch (g.refPoint) {
    case REF_LEFT: e = p.leftE; n = p.leftN; el = p.leftElev; break;
    case REF_RIGHT: e = p.rightE; n = p.rightN; el = p.rightElev; break;
    case REF_LOWEST:
      if (p.leftElev < el) { e = p.leftE; n = p.leftN; el = p.leftElev; }
      if (p.rightElev < el) { e = p.rightE; n = p.rightN; el = p.rightElev; }
      break;
    default: break;
  }
  r.tipElev = el;
  r.refH = el;
  if (!d.set || !f.set) return r;
  r.targetElev = designElevAt(d, f, s, g, e, n);
  r.delta = el - r.targetElev;
  r.leftDelta = p.leftElev - designElevAt(d, f, s, g, p.leftE, p.leftN);
  r.rightDelta = p.rightElev - designElevAt(d, f, s, g, p.rightE, p.rightN);
  r.rel = el - d.elev0;
  r.target = r.targetElev - d.elev0;
  r.state = r.delta > g.tolerance ? 1 : (r.delta < -g.tolerance ? -1 : 0);
  r.approx = !p.horizOk && (g.slopePct != 0 || s.crossPct != 0);
  if (p.horizOk) {
    float az = s.azDeg * kDeg;
    // gradient of the design plane in E/N, along the reach (swing centre -> tip)
    float gE = g.slopePct / 100.0f * sinf(az) + s.crossPct / 100.0f * cosf(az);
    float gN = g.slopePct / 100.0f * cosf(az) - s.crossPct / 100.0f * sinf(az);
    r.slopeArmPct = (gE * cosf(p.reachDir) + gN * sinf(p.reachDir)) * 100.0f;
  }
  r.valid = true;
  return r;
}

// Convert a math heading (rad, CCW from east) to an azimuth (deg, CW from north).
inline float headingToAzDeg(float h) {
  float az = 90.0f - h * kRad;
  while (az < 0) az += 360.0f;
  while (az >= 360.0f) az -= 360.0f;
  return az;
}

}  // namespace grade
