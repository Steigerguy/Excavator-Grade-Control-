// House heading from ONE GNSS antenna + the cab gyro ("swing circle").
//
// The antenna sits off the swing centre. When the house swings, the antenna
// moves on a circle around the swing centre C:
//
//     p_i = C + R(heading_i) * h_i
//
// where h_i is the antenna's horizontal offset from the swing centre in the
// level house frame (forward, left) -- known from the antenna position you
// measured and the current house pitch/roll -- and heading_i = theta0 + psi_i,
// with psi_i the gyro-integrated yaw. Writing R(theta0) = [c -s; s c] makes
// the model LINEAR in (Cx, Cy, c, s), so a small least-squares solve gives the
// swing centre and the heading once the house has swung far enough.
//
// After that, every RTK fix measures heading directly
//     heading = atan2(p - C) - atan2(h)
// and the gyro smooths it between fixes. If the antenna stops matching the
// circle (the machine tracked), the centre is dropped, heading coasts on the
// gyro for a while, and it re-learns on the next swing.
//
// Angles: radians, math convention (0 = East, counter-clockwise positive).
#pragma once
#include <stdint.h>

namespace grade {

class SwingHeading {
 public:
  enum State : uint8_t { LEARNING = 0, LOCKED = 1, COASTING = 2 };

  // Tuning
  float minArcDeg = 70.0f;    // swing needed before a centre is accepted
  float maxResid = 0.035f;    // m, RMS circle-fit residual allowed
  float lostDist = 0.08f;     // m, fix this far off the circle counts as "moved"
  int lostCount = 5;          // consecutive bad fixes before dropping the centre
  float fuseTau = 1.5f;       // s, how hard RTK pulls the gyro heading
  float coastMaxSec = 120.0f; // how long to trust gyro-only heading after losing the centre
  float minLever = 0.25f;     // m, antenna must be at least this far from the swing centre

  void reset();
  // Yaw change from the cab gyro since the last call (rad, CCW +).
  void gyro(float dpsi, float dt);
  // One RTK-fixed antenna position (local E/N, m) and the antenna's level
  // offset from the swing centre (hx forward, hy left, m). dt = time since last fix.
  void fix(float e, float n, float hx, float hy, float dt, bool hasGyro);

  bool valid() const { return state == LOCKED || (state == COASTING && coastSec < coastMaxSec); }
  State state = LEARNING;
  float heading = 0;        // house forward direction
  float centerE = 0, centerN = 0;
  float resid = 0;          // last fit RMS (m)
  float arcDeg = 0;         // swing seen so far while learning (progress)
  float coastSec = 0;

 private:
  struct Sample {
    float e, n, hx, hy, psi;
  };
  static constexpr int kMax = 240;  // 24 s at 10 Hz
  Sample buf_[kMax];
  int count_ = 0;
  float psi_ = 0;       // integrated gyro yaw
  int bad_ = 0;
  bool haveHeading_ = false;

  void push(const Sample& s);
  void dropOldest(int k);
  bool tryLearnGyro();
  bool tryLearnCircle(float lever);
};

}  // namespace grade
