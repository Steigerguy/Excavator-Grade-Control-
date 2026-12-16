// 2D grade logic: benchmark, target depth, slope along the arm, bench transfer.
#pragma once
#include "Kinematics.h"

namespace grade {

enum RefPoint : int8_t { REF_CENTER = 0, REF_LEFT = 1, REF_RIGHT = 2, REF_LOWEST = 3 };

struct GradeSettings {
  float depth = 0;        // grade is this far BELOW the benchmark (m). Negative = above.
  float slopePct = 0;     // grade rises (+) / falls (-) as you reach out from the benchmark
  float tolerance = 0.015f;  // "on grade" window, +/- m
  int8_t refPoint = REF_CENTER;
};

struct GradeState {
  bool benchSet = false;
  float benchH = 0;       // reference-point height when benchmark was taken
  float benchReach = 0;
  bool transferHeld = false;
  float transferRel = 0;  // elevation (relative to bench) of the transfer point
  float transferReachOff = 0;  // transfer point reach minus bench reach (keeps slope continuous)
};

struct GradeReadout {
  bool valid = false;
  float refH = 0;         // height of reference point above ground under swing centre
  float rel = 0;          // height relative to benchmark
  float target = 0;       // target grade height relative to benchmark at this reach
  float delta = 0;        // rel - target: + = bucket ABOVE grade (cut more), - = below (fill)
  float leftDelta = 0, rightDelta = 0;
  int8_t state = 0;       // +1 above, 0 on grade, -1 below
  // 3D extras / drawing
  bool is3D = false;
  bool approx = false;    // 3D slope used without heading (machine position used instead of tip)
  float tipElev = 0, targetElev = 0;
  float slopeArmPct = 0;  // target slope along the arm direction (for the side view)
};

inline float refHeight(const Solution& s, int8_t ref) {
  switch (ref) {
    case REF_LEFT: return s.tipLeft.z;
    case REF_RIGHT: return s.tipRight.z;
    case REF_LOWEST: {
      float m = s.tip.z;
      if (s.tipLeft.z < m) m = s.tipLeft.z;
      if (s.tipRight.z < m) m = s.tipRight.z;
      return m;
    }
    default: return s.tip.z;
  }
}

inline float targetAt(const GradeSettings& set, const GradeState& st, float reach) {
  return -set.depth + set.slopePct / 100.0f * (reach - st.benchReach);
}

inline GradeReadout computeGrade(const Solution& s, const GradeSettings& set, const GradeState& st) {
  GradeReadout r;
  if (!s.valid) return r;
  r.refH = refHeight(s, set.refPoint);
  if (!st.benchSet) return r;
  r.rel = r.refH - st.benchH;
  r.target = targetAt(set, st, s.reach);
  r.delta = r.rel - r.target;
  r.leftDelta = (s.tipLeft.z - st.benchH) - targetAt(set, st, hypotf(s.tipLeft.x, s.tipLeft.y));
  r.rightDelta = (s.tipRight.z - st.benchH) - targetAt(set, st, hypotf(s.tipRight.x, s.tipRight.y));
  r.state = r.delta > set.tolerance ? 1 : (r.delta < -set.tolerance ? -1 : 0);
  r.slopeArmPct = set.slopePct;
  r.valid = true;
  return r;
}

// Bucket tip on the benchmark: zero here.
inline void setBench(GradeState& st, const Solution& s, const GradeSettings& set) {
  st.benchSet = true;
  st.benchH = refHeight(s, set.refPoint);
  st.benchReach = s.reach;
  st.transferHeld = false;
}

// Bench transfer for moving the machine:
//   1. put the tip on a solid point you can reach from the new spot -> holdTransfer
//   2. move, touch the same point again -> resumeTransfer
inline bool holdTransfer(GradeState& st, const Solution& s, const GradeSettings& set) {
  if (!st.benchSet || !s.valid) return false;
  st.transferRel = refHeight(s, set.refPoint) - st.benchH;
  st.transferReachOff = s.reach - st.benchReach;
  st.transferHeld = true;
  return true;
}

inline bool resumeTransfer(GradeState& st, const Solution& s, const GradeSettings& set) {
  if (!st.transferHeld || !s.valid) return false;
  st.benchH = refHeight(s, set.refPoint) - st.transferRel;
  // Slope runs along the arm direction: this assumes the machine moved straight
  // back/forward along the same line (normal for trenching).
  st.benchReach = s.reach - st.transferReachOff;
  st.transferHeld = false;
  return true;
}

}  // namespace grade
