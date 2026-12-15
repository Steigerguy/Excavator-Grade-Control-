// Bucket profiles: swap buckets without re-entering geometry.
//
// A profile holds everything that changes with the bucket:
//   tip length, cutting-edge width, linkage tip angle (tipFromAD),
//   the bucket sensor mounting (direct mode: the sensor rides on the bucket),
//   and all tilt settings (tilt bucket on/off, tilt sensor axes, zero, axis, pivot).
// Machine, boom, stick, guide-link geometry and the guide-link sensor stay shared.
//
// The controller keeps working values in Geometry. Selecting a profile copies
// it in (applyBucket); edits and calibrations are copied back (captureBucket).
//
// BucketAuto watches the tilt sensor: when it shows up, the last used tilt
// profile is selected; when it is gone, the last used plain profile is
// selected and the tablet asks the operator to confirm which bucket is on.
#pragma once
#include <stdint.h>
#include <string.h>
#include "Kinematics.h"

namespace grade {

struct BucketProfile {
  char name[20] = "Bucket 1";
  float tipLen = 0.70f;
  float width = 0.60f;
  float tipFromADDeg = 120.0f;
  Mount mount;                 // bucket sensor (used per bucket in direct mode only)
  bool tilt = false;
  Mount tiltMount;
  float tiltZeroDeg = 0, tiltAxisDeg = 0, tiltPivotAlong = 0, tiltPivotPerp = 0;
};

inline void captureBucket(const Geometry& g, BucketProfile& p) {
  p.tipLen = g.bucketTipLen;
  p.width = g.bucketWidth;
  p.tipFromADDeg = g.tipFromADDeg;
  p.mount = g.bucketMount;
  p.tilt = g.tiltEnabled;
  p.tiltMount = g.tiltMount;
  p.tiltZeroDeg = g.tiltZeroDeg;
  p.tiltAxisDeg = g.tiltAxisDeg;
  p.tiltPivotAlong = g.tiltPivotAlong;
  p.tiltPivotPerp = g.tiltPivotPerp;
}

inline void applyBucket(const BucketProfile& p, Geometry& g) {
  g.bucketTipLen = p.tipLen;
  g.bucketWidth = p.width;
  g.tipFromADDeg = p.tipFromADDeg;
  // In linkage mode the bucket-role sensor is on the guide link, which stays on
  // the machine: keep its mounting and trim when the bucket changes.
  if (g.bucketMode != BUCKET_LINKAGE) g.bucketMount = p.mount;
  g.tiltEnabled = p.tilt;
  g.tiltMount = p.tiltMount;
  g.tiltZeroDeg = p.tiltZeroDeg;
  g.tiltAxisDeg = p.tiltAxisDeg;
  g.tiltPivotAlong = p.tiltPivotAlong;
  g.tiltPivotPerp = p.tiltPivotPerp;
}

struct BucketSet {
  static constexpr int kMax = 8;
  static constexpr uint8_t kNone = 0xFF;
  BucketProfile p[kMax];
  uint8_t count = 1;
  uint8_t active = 0;
  uint8_t lastTilt = kNone, lastPlain = kNone;  // most recently used of each kind

  // Make profile i active and load it into g.
  bool select(uint8_t i, Geometry& g) {
    if (i >= count) return false;
    active = i;
    (p[i].tilt ? lastTilt : lastPlain) = i;
    applyBucket(p[i], g);
    return true;
  }
  // New profile copied from the current working values; becomes active.
  int add(const char* name, Geometry& g) {
    if (count >= kMax) return -1;
    BucketProfile& n = p[count];
    captureBucket(g, n);
    strncpy(n.name, name && *name ? name : "Bucket", sizeof(n.name) - 1);
    n.name[sizeof(n.name) - 1] = 0;
    count++;
    select(count - 1, g);
    return count - 1;
  }
  bool remove(uint8_t i, Geometry& g) {
    if (i >= count || count <= 1) return false;
    for (int k = i; k < count - 1; k++) p[k] = p[k + 1];
    count--;
    auto fix = [&](uint8_t& r) {
      if (r == kNone) return;
      if (r == i) r = kNone;
      else if (r > i) r--;
    };
    fix(lastTilt);
    fix(lastPlain);
    if (active == i) select(0, g);
    else if (active > i) active--;
    return true;
  }
  // Best profile of a kind: the last used one, else the first one found.
  int find(bool tilt) const {
    uint8_t last = tilt ? lastTilt : lastPlain;
    if (last < count && p[last].tilt == tilt) return last;
    for (int k = 0; k < count; k++)
      if (p[k].tilt == tilt) return k;
    return -1;
  }
};

class BucketAuto {
 public:
  enum Event : uint8_t {
    NONE = 0,
    TILT_ON,         // tilt sensor appeared: switched to a tilt profile
    TILT_ON_NONE,    // tilt sensor appeared but there is no tilt profile
    TILT_OFF,        // tilt sensor gone: switched to a plain profile, ask operator to confirm
    TILT_OFF_NONE,   // tilt sensor gone and there is no plain profile
  };
  uint32_t onMs = 1500;   // sensor must be there this long to count as "fitted"
  uint32_t offMs = 3000;  // ...and missing this long to count as "removed"

  // Call every solve cycle. Acts only on changes (plus once at start-up), so a
  // profile the operator picks by hand is left alone.
  Event update(BucketSet& set, Geometry& g, bool tiltSeen, uint32_t nowMs) {
    if (!started_) {
      started_ = true;
      lastSeenMs_ = nowMs;  // "missing" is timed from start-up until first seen
    }
    if (tiltSeen) {
      if (!seen_) seenSince_ = nowMs;
      seen_ = true;
      lastSeenMs_ = nowMs;
    } else {
      seen_ = false;
    }
    bool present = seen_ && nowMs - seenSince_ >= onMs;
    bool absent = !seen_ && nowMs - lastSeenMs_ >= offMs;
    int8_t now = present ? 1 : absent ? 0 : state_;
    if (now == state_ || now < 0) return NONE;
    state_ = now;
    bool want = now == 1;
    if (set.p[set.active].tilt == want) return NONE;  // already right
    int k = set.find(want);
    if (k < 0) return want ? TILT_ON_NONE : TILT_OFF_NONE;
    set.select((uint8_t)k, g);
    return want ? TILT_ON : TILT_OFF;
  }

 private:
  bool started_ = false, seen_ = false;
  int8_t state_ = -1;  // -1 unknown, 0 absent, 1 present
  uint32_t lastSeenMs_ = 0, seenSince_ = 0;
};

}  // namespace grade
