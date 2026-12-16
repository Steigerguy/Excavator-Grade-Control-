// Host unit tests for the kinematics core:  pio test -e native
//
// A small "simulator" builds the raw sensor vectors a real machine would
// produce for known joint angles (with odd sensor mountings, side lean,
// machine pitch, linkage and tilt), then checks the solver gets back the
// true bucket position.
#include <stdio.h>
#include <unity.h>
#include <Kinematics.h>
#include <Grade.h>

using namespace grade;

static const float kTol = 0.0005f;  // 0.5 mm

// Link-frame up vector for a link at in-plane angle alpha (rad) with plane lean beta.
static Vec3 linkUp(float alpha, float beta, const Mount& m) {
  float a = alpha - m.offsetDeg * kDeg;  // what the misaligned sensor actually sees
  return unmap(Vec3(sinf(a) * cosf(beta), cosf(a) * cosf(beta), sinf(beta)), m);
}

static Vec3 planeDir(float a, float beta) {
  return Vec3(cosf(a), sinf(a) * sinf(beta), sinf(a) * cosf(beta));
}

void setUp() {}
void tearDown() {}

void test_level_direct() {
  Geometry g;
  g.cabEnabled = false;
  SensorSet s;
  float aB = 30 * kDeg, aS = -70 * kDeg, aT = -100 * kDeg;
  s.have[ROLE_BOOM] = s.have[ROLE_STICK] = s.have[ROLE_BUCKET] = true;
  s.up[ROLE_BOOM] = linkUp(aB, 0, g.boomMount);
  s.up[ROLE_STICK] = linkUp(aS, 0, g.stickMount);
  s.up[ROLE_BUCKET] = linkUp(aT, 0, g.bucketMount);
  Solution sol = solve(g, s);
  TEST_ASSERT_TRUE(sol.valid);
  float h = g.footUp + g.boomLen * sinf(aB) + g.stickLen * sinf(aS) + g.bucketTipLen * sinf(aT);
  float r = g.footFwd + g.boomLen * cosf(aB) + g.stickLen * cosf(aS) + g.bucketTipLen * cosf(aT);
  TEST_ASSERT_FLOAT_WITHIN(kTol, h, sol.tip.z);
  TEST_ASSERT_FLOAT_WITHIN(kTol, r, sol.reach);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, -70, sol.stickDeg);
}

void test_stick_past_vertical_and_odd_mounts() {
  Geometry g;
  g.cabEnabled = false;
  g.boomMount = {AX_NY, AX_PX, 3.0f};   // sideways board, 3 deg misaligned
  g.stickMount = {AX_PZ, AX_NY, -7.5f};
  g.bucketMount = {AX_NX, AX_NZ, 12.0f};
  SensorSet s;
  float beta = 6 * kDeg;  // machine on a side slope
  float aB = 45 * kDeg, aS = -120 * kDeg, aT = 160 * kDeg;  // stick tucked past vertical
  s.have[ROLE_BOOM] = s.have[ROLE_STICK] = s.have[ROLE_BUCKET] = true;
  s.up[ROLE_BOOM] = linkUp(aB, beta, g.boomMount);
  s.up[ROLE_STICK] = linkUp(aS, beta, g.stickMount);
  s.up[ROLE_BUCKET] = linkUp(aT, beta, g.bucketMount);
  Solution sol = solve(g, s);
  TEST_ASSERT_TRUE(sol.valid);
  Vec3 tip = Vec3(g.footFwd, 0, g.footUp) + planeDir(aB, beta) * g.boomLen +
             planeDir(aS, beta) * g.stickLen + planeDir(aT, beta) * g.bucketTipLen;
  TEST_ASSERT_FLOAT_WITHIN(kTol, tip.z, sol.tip.z);
  TEST_ASSERT_FLOAT_WITHIN(kTol, tip.y, sol.tip.y);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 6, sol.leanDeg);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 160, sol.bucketDeg);
}

void test_cab_pitch_moves_foot() {
  Geometry g;
  g.cabEnabled = true;
  g.cabMount = {AX_PY, AX_PZ, 0};  // board Y points forward
  SensorSet s;
  float pitch = 8 * kDeg;  // nose up
  // up in (fwd, up, right) frame
  s.have[ROLE_CAB] = true;
  s.up[ROLE_CAB] = unmap(Vec3(sinf(pitch), cosf(pitch), 0), g.cabMount);
  s.have[ROLE_BOOM] = s.have[ROLE_STICK] = s.have[ROLE_BUCKET] = true;
  s.up[ROLE_BOOM] = linkUp(0, 0, g.boomMount);
  s.up[ROLE_STICK] = linkUp(-90 * kDeg, 0, g.stickMount);
  s.up[ROLE_BUCKET] = linkUp(-90 * kDeg, 0, g.bucketMount);
  Solution sol = solve(g, s);
  TEST_ASSERT_TRUE(sol.valid);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 8, sol.pitchDeg);
  float footH = g.footFwd * sinf(pitch) + g.footUp * cosf(pitch);
  TEST_ASSERT_FLOAT_WITHIN(kTol, footH - g.stickLen - g.bucketTipLen, sol.tip.z);
}

void test_cab_level_calibration() {
  Geometry g;
  SensorSet s;
  s.have[ROLE_CAB] = true;
  // Board mounted 2.5 deg off in pitch and 1 deg in roll on level ground
  Vec3 mis = Vec3(sinf(2.5f * kDeg), cosf(2.5f * kDeg), 0);
  mis = rotateAbout(mis, Vec3(1, 0, 0), 1 * kDeg).normalized();
  s.up[ROLE_CAB] = unmap(mis, g.cabMount);
  TEST_ASSERT_TRUE(calibrateCabLevel(g, s));
  s.have[ROLE_BOOM] = s.have[ROLE_STICK] = s.have[ROLE_BUCKET] = true;
  s.up[ROLE_BOOM] = linkUp(0, 0, g.boomMount);
  s.up[ROLE_STICK] = linkUp(0, 0, g.stickMount);
  s.up[ROLE_BUCKET] = linkUp(0, 0, g.bucketMount);
  Solution sol = solve(g, s);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 0, sol.pitchDeg);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 0, sol.rollDeg);
  TEST_ASSERT_FLOAT_WITHIN(kTol, g.footUp, sol.foot.z);
}

// Find the guide-link angle that produces a given bucket angle (inverse linkage).
// prevC carries the last pose so the simulated linkage moves continuously like a real one.
static bool guideFor(const Geometry& g, float stick, float tip, float& guide, float prevC[2]) {
  float aAD = tip - g.tipFromADDeg * kDeg;
  float Du = g.adLen * cosf(aAD), Dv = g.adLen * sinf(aAD);
  float su = cosf(stick), sv = sinf(stick), nu = -sv, nv = su;
  float Bu = g.linkBx * su + g.linkBy * nu, Bv = g.linkBx * sv + g.linkBy * nv;
  float du = Du - Bu, dv = Dv - Bv, d = hypotf(du, dv);
  float r1 = g.guideLen, r2 = g.hLinkLen;
  if (d > r1 + r2 || d < fabsf(r1 - r2)) return false;
  float a = (r1 * r1 - r2 * r2 + d * d) / (2 * d), h = sqrtf(r1 * r1 - a * a);
  float eu = du / d, ev = dv / d;
  float C1u = Bu + a * eu - h * ev, C1v = Bv + a * ev + h * eu;
  float C2u = Bu + a * eu + h * ev, C2v = Bv + a * ev - h * eu;
  // Same assembly as the machine: cross(A->C, A->D) has the sign linkBranch (A is the origin)
  bool ok1 = ((C1u * Dv - C1v * Du) < 0) == (g.linkBranch < 0);
  bool ok2 = ((C2u * Dv - C2v * Du) < 0) == (g.linkBranch < 0);
  if (!ok1 && !ok2) return false;
  bool pick1 = ok1;
  if (ok1 && ok2)
    pick1 = hypotf(C1u - prevC[0], C1v - prevC[1]) < hypotf(C2u - prevC[0], C2v - prevC[1]);
  float Cu = pick1 ? C1u : C2u, Cv = pick1 ? C1v : C2v;
  guide = atan2f(Cv - Bv, Cu - Bu);
  prevC[0] = Cu;
  prevC[1] = Cv;
  return true;
}

void test_linkage_bucket() {
  Geometry g;
  g.cabEnabled = false;
  g.bucketMode = BUCKET_LINKAGE;
  g.bucketMount = {AX_PX, AX_PZ, 4.0f};
  float stick = -80 * kDeg;
  int tested = 0;
  // Sweep from mid-range out to each end, in small steps like a real bucket.
  for (int dir = -1; dir <= 1; dir += 2) {
    float prevC[2] = {0, 0.4f};  // start pose: guide link up on the cylinder side
    for (float tipDeg = -60; tipDeg >= -180 && tipDeg <= 60; tipDeg += dir) {
      float tip = tipDeg * kDeg, guide;
      if (!guideFor(g, stick, tip, guide, prevC)) break;
      SensorSet s;
      s.have[ROLE_BOOM] = s.have[ROLE_STICK] = s.have[ROLE_BUCKET] = true;
      s.up[ROLE_BOOM] = linkUp(20 * kDeg, 0, g.boomMount);
      s.up[ROLE_STICK] = linkUp(stick, 0, g.stickMount);
      s.up[ROLE_BUCKET] = linkUp(guide, 0, g.bucketMount);
      Solution sol = solve(g, s);
      TEST_ASSERT_TRUE_MESSAGE(sol.valid, sol.error);
      TEST_ASSERT_FLOAT_WITHIN(0.05f, tipDeg, sol.bucketDeg);
      tested++;
    }
  }
  printf("  linkage poses tested: %d\n", tested);
  TEST_ASSERT_TRUE(tested >= 80);
}

void test_tilt_bucket() {
  Geometry g;
  g.cabEnabled = false;
  g.tiltEnabled = true;
  g.tiltMount = {AX_PY, AX_NX, 0};
  g.tiltAxisDeg = 10;
  g.tiltPivotPerp = 0.12f;  // tilt axis above the A->tip line, so the tip swings
  g.bucketWidth = 0.9f;
  float beta = 4 * kDeg;
  float aB = 10 * kDeg, aS = -60 * kDeg, aT = -60 * kDeg;
  for (float tiltDeg = -40; tiltDeg <= 40; tiltDeg += 20) {
    float tau = tiltDeg * kDeg;
    SensorSet s;
    s.have[ROLE_BOOM] = s.have[ROLE_STICK] = s.have[ROLE_BUCKET] = s.have[ROLE_TILT] = true;
    s.up[ROLE_BOOM] = linkUp(aB, beta, g.boomMount);
    s.up[ROLE_STICK] = linkUp(aS, beta, g.stickMount);
    s.up[ROLE_BUCKET] = linkUp(aT, beta, g.bucketMount);
    // Build the tilting body's axes in the world and read "up" in them.
    float aAx = aT + g.tiltAxisDeg * kDeg;
    Vec3 t = planeDir(aAx, beta);
    Vec3 q(0, sinf(beta), cosf(beta));
    Vec3 qt = Vec3(1, 0, 0) * -sinf(aAx) + q * cosf(aAx);
    Vec3 cR(0, -cosf(beta), sinf(beta));
    Vec3 qt2 = rotateAbout(qt, t, tau), c2 = rotateAbout(cR, t, tau);
    Vec3 Z(0, 0, 1);
    s.up[ROLE_TILT] = unmap(Vec3(Z.dot(t), Z.dot(qt2), Z.dot(c2)), g.tiltMount);

    Solution sol = solve(g, s);
    TEST_ASSERT_TRUE_MESSAGE(sol.valid, sol.error);
    TEST_ASSERT_TRUE(sol.tiltValid);
    TEST_ASSERT_FLOAT_WITHIN(0.02f, tiltDeg, sol.tiltDeg);

    Vec3 A = Vec3(g.footFwd, 0, g.footUp) + planeDir(aB, beta) * g.boomLen + planeDir(aS, beta) * g.stickLen;
    Vec3 tip0 = A + planeDir(aT, beta) * g.bucketTipLen;
    Vec3 pivot = A + qt * g.tiltPivotPerp;
    Vec3 right = pivot + rotateAbout(tip0 + cR * 0.45f - pivot, t, tau);
    Vec3 left = pivot + rotateAbout(tip0 - cR * 0.45f - pivot, t, tau);
    TEST_ASSERT_FLOAT_WITHIN(kTol, right.z, sol.tipRight.z);
    TEST_ASSERT_FLOAT_WITHIN(kTol, left.z, sol.tipLeft.z);
    if (tiltDeg > 0) TEST_ASSERT_TRUE(sol.tipRight.z < sol.tipLeft.z);  // + = right corner down
  }
}

void test_link_calibration() {
  Geometry g;
  g.cabEnabled = false;
  g.stickMount.offsetDeg = 0;
  SensorSet s;
  s.have[ROLE_STICK] = true;
  Mount real = g.stickMount;
  real.offsetDeg = 5.5f;  // the board is actually 5.5 deg off
  s.up[ROLE_STICK] = linkUp(-45 * kDeg, 0, real);
  TEST_ASSERT_TRUE(calibrateLink(g, s, ROLE_STICK, -45));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 5.5f, g.stickMount.offsetDeg);
}

void test_bench_and_transfer() {
  Solution s;
  s.valid = true;
  s.tip = s.tipLeft = s.tipRight = Vec3(4, 0, 0.5f);
  s.reach = 4;
  GradeSettings set;
  set.depth = 0.8f;
  set.slopePct = -2;
  GradeState st;
  setBench(st, s, set);
  // Dig 3 m in, 1.0 m below bench: target there is -0.8 + 0.02*... = -0.8 - (-0.02*-1)
  s.tip = s.tipLeft = s.tipRight = Vec3(3, 0, -0.5f);
  s.reach = 3;
  GradeReadout r = computeGrade(s, set, st);
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, -0.78f, r.target);
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, -0.22f, r.delta);
  TEST_ASSERT_EQUAL(-1, r.state);

  // Transfer: hold on a rock at reach 3, machine backs up 2 m, rock now at reach 5 and different height
  holdTransfer(st, s, set);
  float before = r.delta;
  s.tip = s.tipLeft = s.tipRight = Vec3(5, 0, 0.1f);
  s.reach = 5;
  TEST_ASSERT_TRUE(resumeTransfer(st, s, set));
  r = computeGrade(s, set, st);
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, before, r.delta);
}

// Boom swing: a full 3D rigid-body model (house pitched and rolled, boom swung
// about the kingpin, arm angles relative to the swing bracket) produces the
// sensor readings; the solver must find the tip in the level house frame.
struct SwingCase {
  float pitch, roll, swing, boom, stick, bucket;  // deg; arm angles relative to the bracket
};
static void runSwingCase(const SwingCase& k, Geometry g) {
  g.cabEnabled = true;
  g.swingEnabled = true;
  g.footFwd = 0.38f;
  g.footUp = 0.92f;
  g.swingPivotFwd = 0.14f;
  g.swingPivotLeft = 0.04f;
  g.swingZeroV = 2.41f;
  g.swingDegPerV = -64.0f;  // sensor volts fall when the boom swings left
  g.boomMount = {AX_NY, AX_PX, 0};
  g.stickMount = {AX_PZ, AX_NY, 0};
  g.bucketMount = {AX_NX, AX_NZ, 0};
  g.cabMount = {AX_PY, AX_PZ, 0};

  // House orientation (world Z up): pitch about the left axis, then roll about forward.
  Vec3 F(1, 0, 0), L(0, 1, 0), U(0, 0, 1);
  float p = -k.pitch * kDeg;  // rotateAbout(+Y) by + turns the nose down
  F = rotateAbout(F, Vec3(0, 1, 0), p);
  U = rotateAbout(U, Vec3(0, 1, 0), p);
  L = rotateAbout(L, F, k.roll * kDeg);
  U = rotateAbout(U, F, k.roll * kDeg);
  Vec3 R = L * -1.0f;
  auto body = [&](float fwd, float left, float up) { return F * fwd + L * left + U * up; };

  float ph = k.swing * kDeg;
  Vec3 d = F * cosf(ph) + L * sinf(ph);      // bracket forward
  Vec3 pin = F * sinf(ph) - L * cosf(ph);    // pin axis, right
  float dx = g.footFwd - g.swingPivotFwd, dy = -g.swingPivotLeft;
  Vec3 foot = body(g.swingPivotFwd + cosf(ph) * dx - sinf(ph) * dy,
                   g.swingPivotLeft + sinf(ph) * dx + cosf(ph) * dy, g.footUp);
  auto linkDir = [&](float th) { return d * cosf(th * kDeg) + U * sinf(th * kDeg); };
  Vec3 tip = foot + linkDir(k.boom) * g.boomLen + linkDir(k.stick) * g.stickLen + linkDir(k.bucket) * g.bucketTipLen;

  const Vec3 Z(0, 0, 1);
  auto sensor = [&](float th, const Mount& m) {
    Vec3 a = linkDir(th), c = pin, b = c.cross(a);
    return unmap(Vec3(Z.dot(a), Z.dot(b), Z.dot(c)), m);
  };
  SensorSet s;
  s.have[ROLE_CAB] = s.have[ROLE_BOOM] = s.have[ROLE_STICK] = s.have[ROLE_BUCKET] = s.have[ROLE_SWING] = true;
  s.up[ROLE_CAB] = unmap(Vec3(Z.dot(F), Z.dot(U), Z.dot(R)), g.cabMount);
  s.up[ROLE_BOOM] = sensor(k.boom, g.boomMount);
  s.up[ROLE_STICK] = sensor(k.stick, g.stickMount);
  s.up[ROLE_BUCKET] = sensor(k.bucket, g.bucketMount);
  s.up[ROLE_SWING] = Vec3(g.swingZeroV + k.swing / g.swingDegPerV, 0, 0);

  Solution sol = solve(g, s);
  TEST_ASSERT_TRUE(sol.valid);
  // expected tip in the level house frame
  Vec3 Fh = Vec3(F.x, F.y, 0).normalized(), Lh = Z.cross(Fh);
  TEST_ASSERT_FLOAT_WITHIN(kTol, tip.dot(Fh), sol.tip.x);
  TEST_ASSERT_FLOAT_WITHIN(kTol, tip.dot(Lh), sol.tip.y);
  TEST_ASSERT_FLOAT_WITHIN(kTol, tip.z, sol.tip.z);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, k.swing, sol.swingDeg);
  TEST_ASSERT_FLOAT_WITHIN(kTol, hypotf(tip.dot(Fh), tip.dot(Lh)), sol.reach);
}

void test_boom_swing() {
  Geometry g;
  const SwingCase cases[] = {
      {0, 0, 0, 20, -60, -100},     {0, 0, 50, 20, -60, -100},   {0, 0, -45, 35, -95, -140},
      {6, -4, 40, 10, -70, -90},    {-5, 7, -55, 40, -120, 150}, {3, 3, 70, -5, -40, -80},
  };
  for (const auto& k : cases) runSwingCase(k, g);

  // Level, boom swung 50 deg left: the tip is far out to the left of the centre line.
  SensorSet s;
  g.swingEnabled = true;
  s.have[ROLE_BOOM] = s.have[ROLE_STICK] = s.have[ROLE_BUCKET] = true;
  s.have[ROLE_CAB] = true;
  s.up[ROLE_CAB] = unmap(Vec3(0, 1, 0), g.cabMount);
  s.up[ROLE_BOOM] = linkUp(0, 0, g.boomMount);
  s.up[ROLE_STICK] = linkUp(0, 0, g.stickMount);
  s.up[ROLE_BUCKET] = linkUp(0, 0, g.bucketMount);
  Solution sol = solve(g, s);
  TEST_ASSERT_FALSE(sol.valid);  // swing sensor enabled but not on the bus

  // Calibration: zero with the boom straight, then the scale from a known swing.
  s.have[ROLE_SWING] = true;
  s.up[ROLE_SWING] = Vec3(1.73f, 0, 0);
  TEST_ASSERT_TRUE(calibrateSwing(g, s, 0));
  s.up[ROLE_SWING] = Vec3(2.53f, 0, 0);
  TEST_ASSERT_TRUE(calibrateSwing(g, s, 50));
  sol = solve(g, s);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 50, sol.swingDeg);
  float r = g.boomLen + g.stickLen + g.bucketTipLen + (g.footFwd - g.swingPivotFwd);
  TEST_ASSERT_FLOAT_WITHIN(kTol, g.swingPivotFwd + r * cosf(50 * kDeg), sol.tip.x);
  TEST_ASSERT_FLOAT_WITHIN(kTol, r * sinf(50 * kDeg), sol.tip.y);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 50, sol.armYaw * kRad);
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_level_direct);
  RUN_TEST(test_stick_past_vertical_and_odd_mounts);
  RUN_TEST(test_cab_pitch_moves_foot);
  RUN_TEST(test_cab_level_calibration);
  RUN_TEST(test_linkage_bucket);
  RUN_TEST(test_tilt_bucket);
  RUN_TEST(test_link_calibration);
  RUN_TEST(test_bench_and_transfer);
  RUN_TEST(test_boom_swing);
  return UNITY_END();
}
