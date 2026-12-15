// Host unit tests: CAN format, UBX/NMEA, NTRIP GGA, local frame,
// swing-circle heading and 3D grade.   pio test -e native
#include <stdio.h>
#include <string.h>
#include <unity.h>
#include <Protocol.h>
#include <Gnss.h>
#include <Heading.h>
#include <Grade3D.h>

using namespace grade;

void setUp() {}
void tearDown() {}

// Deterministic noise in [-1, 1]
static uint32_t rng = 12345;
static float noise() {
  rng = rng * 1664525u + 1013904223u;
  return ((rng >> 8) & 0xFFFF) / 32767.5f - 1.0f;
}

void test_can_roundtrip() {
  uint8_t d[8];
  float up[3] = {0.12345f, -0.99f, 0.0004f}, out[3];
  uint8_t fl, sq;
  canEncodeGravity(up, PF_SENSOR_OK | PF_STILL, 77, d);
  canDecodeGravity(d, out, fl, sq);
  for (int i = 0; i < 3; i++) TEST_ASSERT_FLOAT_WITHIN(1.0f / 32000, up[i], out[i]);
  TEST_ASSERT_EQUAL(PF_SENSOR_OK | PF_STILL, fl);
  TEST_ASSERT_EQUAL(77, sq);

  float g[3] = {1.5f, -0.002f, 0}, go[3];
  canEncodeGyro(g, d);
  canDecodeGyro(d, go);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.5f, go[0]);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, -0.002f, go[1]);

  float t, b;
  uint8_t ty, ver;
  uint16_t er;
  canEncodeStatus(23.4f, 3.91f, SENSOR_TYPE_SCL3300, 5, d);
  canDecodeStatus(d, t, b, ty, ver, er);
  TEST_ASSERT_FLOAT_WITHIN(0.05f, 23.4f, t);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 3.91f, b);
  TEST_ASSERT_EQUAL(SENSOR_TYPE_SCL3300, ty);
  TEST_ASSERT_EQUAL(5, er);

  uint8_t role, msg;
  TEST_ASSERT_TRUE(canDecodeId(canId(ROLE_TILT, CAN_GYRO), role, msg));
  TEST_ASSERT_EQUAL(ROLE_TILT, role);
  TEST_ASSERT_EQUAL(CAN_GYRO, msg);
  TEST_ASSERT_TRUE(!canDecodeId(0x123, role, msg));
}

static void put4(uint8_t* p, int32_t v) { for (int i = 0; i < 4; i++) p[i] = (v >> (8 * i)) & 0xFF; }

void test_ubx_navpvt() {
  uint8_t pl[92] = {};
  put4(pl + 0, 123456);
  pl[8] = 14; pl[9] = 30; pl[10] = 5;
  pl[20] = 3;
  pl[21] = 0x01 | (2 << 6);  // fix ok, RTK fixed
  pl[23] = 21;
  put4(pl + 24, (int32_t)(-97.1234567 * 1e7));
  put4(pl + 28, (int32_t)(46.7654321 * 1e7));
  put4(pl + 32, 312456);   // ellipsoid 312.456
  put4(pl + 36, 340123);   // msl 340.123
  put4(pl + 40, 14);
  put4(pl + 44, 21);
  pl[76] = 120;  // pDOP 1.20
  uint8_t frame[120];
  size_t n = ubxFrame(0x01, 0x07, pl, 92, frame, sizeof(frame));
  TEST_ASSERT_EQUAL(100, (int)n);

  UbxParser ps;
  // some junk and an NMEA line first
  const char* junk = "$GNGGA,garbage\r\n\xB5\x01";
  bool got = false;
  for (const char* c = junk; *c; c++) got |= ps.feed((uint8_t)*c);
  for (size_t i = 0; i < n; i++) got = ps.feed(frame[i]);
  TEST_ASSERT_TRUE(got);
  TEST_ASSERT_EQUAL(0x01, ps.cls());
  TEST_ASSERT_EQUAL(0x07, ps.id());
  NavPvt p;
  TEST_ASSERT_TRUE(decodeNavPvt(ps.payload(), ps.length(), p));
  TEST_ASSERT_EQUAL(2, p.carrSoln);
  TEST_ASSERT_TRUE(p.gnssFixOk);
  TEST_ASSERT_EQUAL(21, p.numSV);
  TEST_ASSERT_FLOAT_WITHIN(1e-7, 46.7654321, p.lat);
  TEST_ASSERT_FLOAT_WITHIN(1e-7, -97.1234567, p.lon);
  TEST_ASSERT_FLOAT_WITHIN(0.0005f, 340.123f, p.heightMsl);
  TEST_ASSERT_FLOAT_WITHIN(0.0005f, 0.014f, p.hAcc);

  // corrupt checksum is rejected
  frame[50] ^= 0xFF;
  got = false;
  for (size_t i = 0; i < n; i++) got = ps.feed(frame[i]);
  TEST_ASSERT_TRUE(!got);

  // GGA from it passes an NMEA checksum check and reports RTK fixed (4)
  char gga[120];
  TEST_ASSERT_TRUE(buildGga(p, gga, sizeof(gga)) > 40);
  printf("  %s", gga);
  NmeaSniffer sn;
  bool ok = false;
  for (char* c = gga; *c; c++) ok |= sn.feed((uint8_t)*c);
  TEST_ASSERT_TRUE(ok);
  TEST_ASSERT_TRUE(strstr(gga, ",4,21,") != nullptr);
  TEST_ASSERT_TRUE(strstr(gga, "4645.9259260,N,09707.4074020,W") != nullptr);
}

void test_valset() {
  ValItem it[16];
  int n = f9pConfigItems(it, 16);
  uint8_t buf[200];
  size_t len = buildValset(it, n, 0x03, buf, sizeof(buf));
  TEST_ASSERT_TRUE(len > 8);
  UbxParser ps;
  bool got = false;
  for (size_t i = 0; i < len; i++) got = ps.feed(buf[i]);
  TEST_ASSERT_TRUE(got);
  TEST_ASSERT_EQUAL(0x06, ps.cls());
  TEST_ASSERT_EQUAL(0x8A, ps.id());
  // first item: key 0x30210001 (2-byte value 100)
  const uint8_t* p = ps.payload();
  TEST_ASSERT_EQUAL(0x03, p[1]);
  TEST_ASSERT_EQUAL(0x01, p[4]);
  TEST_ASSERT_EQUAL(0x30, p[7]);
  TEST_ASSERT_EQUAL(100, p[8] | (p[9] << 8));
}

void test_local_frame() {
  LocalFrame f;
  f.setOrigin(46.0, -97.0);
  float e, n;
  f.toEN(46.0 + 1e-5, -97.0 + 1e-5, e, n);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 1.1115f, n);  // ~1.11 m per 1e-5 deg lat
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.7737f, e);  // cos(46) shorter in longitude
  double la, lo;
  f.toLatLon(123.4f, -56.7f, la, lo);
  f.toEN(la, lo, e, n);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 123.4f, e);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, -56.7f, n);
}

// Simulated machine: swing centre C, house heading th(t), tilted house, 1 cm RTK noise.
struct SimMachine {
  float ce = 10, cn = 20, th = 0.7f;
  Vec3 up;  // cab up (fwd, up, right)
  Settings3D s;
  SimMachine() {
    float pitch = 3 * kDeg, roll = -2 * kDeg;
    up = Vec3(sinf(pitch), cosf(pitch) * cosf(roll), sinf(roll)).normalized();
    s.antFwd = -0.35f; s.antLeft = 0.55f; s.antUp = 2.4f;
  }
  void antenna(float& e, float& n, float& hx, float& hy, float nz) {
    Vec3 a = bodyToLevel(up, s.antFwd, s.antLeft, s.antUp);
    hx = a.x; hy = a.y;
    float c = cosf(th), sn = sinf(th);
    e = ce + c * a.x - sn * a.y + nz * noise();
    n = cn + sn * a.x + c * a.y + nz * noise();
  }
};

static float angDiffDeg(float a, float b) {
  float d = (a - b) * kRad;
  while (d > 180) d -= 360;
  while (d < -180) d += 360;
  return d;
}

void test_swing_heading_gyro() {
  SimMachine m;
  SwingHeading h;
  h.reset();
  const float dt = 0.1f, bias = 0.002f;  // 0.1 deg/s gyro bias
  // swing 0 -> 120 deg over 12 s, then back
  for (int i = 0; i < 400 && h.state != SwingHeading::LOCKED; i++) {
    float rate = (i < 120 ? 1 : -1) * 10 * kDeg;
    m.th += rate * dt;
    h.gyro((rate + bias) * dt, dt);
    float e, n, hx, hy;
    m.antenna(e, n, hx, hy, 0.01f);
    h.fix(e, n, hx, hy, dt, true);
  }
  TEST_ASSERT_EQUAL(SwingHeading::LOCKED, h.state);
  printf("  learned after %.0f deg swing, resid %.1f mm, centre err %.1f cm, heading err %.2f deg\n", h.arcDeg,
         h.resid * 1000, hypotf(h.centerE - m.ce, h.centerN - m.cn) * 100, angDiffDeg(h.heading, m.th));
  TEST_ASSERT_FLOAT_WITHIN(0.03f, m.ce, h.centerE);
  TEST_ASSERT_FLOAT_WITHIN(0.03f, m.cn, h.centerN);
  TEST_ASSERT_FLOAT_WITHIN(1.5f, 0, angDiffDeg(h.heading, m.th));

  // keep digging/swinging for 2 minutes: heading stays good despite gyro bias
  float worst = 0;
  for (int i = 0; i < 1200; i++) {
    float rate = sinf(i * 0.02f) * 20 * kDeg;
    m.th += rate * dt;
    h.gyro((rate + bias) * dt, dt);
    float e, n, hx, hy;
    m.antenna(e, n, hx, hy, 0.01f);
    h.fix(e, n, hx, hy, dt, true);
    if (i > 50) worst = fmaxf(worst, fabsf(angDiffDeg(h.heading, m.th)));
  }
  printf("  worst heading error over 2 min of swinging: %.2f deg\n", worst);
  TEST_ASSERT_EQUAL(SwingHeading::LOCKED, h.state);
  TEST_ASSERT_TRUE(worst < 1.5f);

  // machine tracks 2 m: centre dropped, heading coasts on gyro
  for (int i = 0; i < 20; i++) {
    m.ce += 0.1f;
    float e, n, hx, hy;
    h.gyro(bias * dt, dt);
    m.antenna(e, n, hx, hy, 0.01f);
    h.fix(e, n, hx, hy, dt, true);
  }
  TEST_ASSERT_EQUAL(SwingHeading::COASTING, h.state);
  TEST_ASSERT_TRUE(h.valid());
  TEST_ASSERT_FLOAT_WITHIN(1.5f, 0, angDiffDeg(h.heading, m.th));

  // swing again at the new spot -> re-locks on the new centre
  for (int i = 0; i < 300 && h.state != SwingHeading::LOCKED; i++) {
    float rate = -12 * kDeg;
    m.th += rate * dt;
    h.gyro((rate + bias) * dt, dt);
    float e, n, hx, hy;
    m.antenna(e, n, hx, hy, 0.01f);
    h.fix(e, n, hx, hy, dt, true);
  }
  TEST_ASSERT_EQUAL(SwingHeading::LOCKED, h.state);
  TEST_ASSERT_FLOAT_WITHIN(0.04f, m.ce, h.centerE);
}

void test_swing_heading_no_gyro() {
  SimMachine m;
  m.up = Vec3(0, 1, 0);  // level (circle fit ignores tilt)
  SwingHeading h;
  h.reset();
  for (int i = 0; i < 300 && h.state != SwingHeading::LOCKED; i++) {
    m.th += 8 * kDeg * 0.1f;
    float e, n, hx, hy;
    m.antenna(e, n, hx, hy, 0.01f);
    h.fix(e, n, hx, hy, 0.1f, false);
  }
  TEST_ASSERT_EQUAL(SwingHeading::LOCKED, h.state);
  TEST_ASSERT_FLOAT_WITHIN(3.0f, 0, angDiffDeg(h.heading, m.th));
}

void test_pose_and_design() {
  // Level machine, facing north-east (heading 45 deg math = az 45), tip 4 m out at -0.5 m
  Solution sol;
  sol.valid = true;
  sol.cabValid = true;
  sol.cabUp = Vec3(0, 1, 0);
  sol.tip = Vec3(4, 0, -0.5f);
  sol.tipLeft = Vec3(4, 0.3f, -0.5f);
  sol.tipRight = Vec3(4, -0.3f, -0.5f);
  Settings3D s;
  s.antFwd = 0;
  s.antLeft = 0;
  s.antUp = 2.5f;
  AntennaFix a{true, 100, 200, 312.0f};
  float hd = 45 * kDeg;
  Pose3D p = computePose3D(sol, s, a, true, hd);
  TEST_ASSERT_TRUE(p.ok);
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, 312.0f - 2.5f - 0.5f, p.tipElev);
  TEST_ASSERT_FLOAT_WITHIN(1e-3f, 100 + 4 * 0.70711f, p.tipE);
  TEST_ASSERT_FLOAT_WITHIN(1e-3f, 200 + 4 * 0.70711f, p.tipN);
  TEST_ASSERT_TRUE(p.leftN > p.rightN);  // left of north-east is more north
  TEST_ASSERT_FLOAT_WITHIN(1e-3f, 45, headingToAzDeg(hd));

  // Design: point at the antenna position, grade 1.0 m below, rising 2 % to the east, 1 % cross
  LocalFrame f;
  f.setOrigin(46, -97);
  Design3D d;
  d.set = true;
  f.toLatLon(100, 200, d.lat0, d.lon0);
  d.elev0 = 310.0f;
  GradeSettings g;
  g.depth = 1.0f;
  g.slopePct = 2;
  s.azDeg = 90;
  s.crossPct = 1;  // rises to the right of east = to the south
  float de = 4 * 0.70711f, dn = 4 * 0.70711f;
  float expect = 309.0f + 0.02f * de - 0.01f * dn;
  TEST_ASSERT_FLOAT_WITHIN(1e-3f, expect, designElevAt(d, f, s, g, 100 + de, 200 + dn));
  GradeReadout r = computeGrade3D(p, d, f, s, g);
  TEST_ASSERT_TRUE(r.valid);
  TEST_ASSERT_FLOAT_WITHIN(1e-3f, p.tipElev - expect, r.delta);
  // slope along the arm (pointing NE): 2%*sin45 - 1%*cos45
  TEST_ASSERT_FLOAT_WITHIN(1e-3f, (0.02f - 0.01f) * 0.70711f * 100, r.slopeArmPct);
  TEST_ASSERT_TRUE(!r.approx);

  // Without heading, a sloped design is flagged approximate
  Pose3D p2 = computePose3D(sol, s, a, false, 0);
  GradeReadout r2 = computeGrade3D(p2, d, f, s, g);
  TEST_ASSERT_TRUE(r2.approx);
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, p.tipElev, p2.tipElev);  // elevation never needs heading
}

void test_tilted_antenna_elevation() {
  // House pitched 5 deg nose-down: antenna 2.4 m up and 0.4 m behind the swing centre
  Solution sol;
  sol.valid = true;
  sol.cabValid = true;
  float pt = -5 * kDeg;
  sol.cabUp = Vec3(sinf(pt), cosf(pt), 0);
  sol.tip = Vec3(4, 0, -1.0f);
  Settings3D s;
  s.antFwd = -0.4f;
  s.antLeft = 0;
  s.antUp = 2.4f;
  AntennaFix a{true, 0, 0, 100.0f};
  Pose3D p = computePose3D(sol, s, a, false, 0);
  float antH = -0.4f * sinf(pt) + 2.4f * cosf(pt);
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, 100.0f - antH - 1.0f, p.tipElev);
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_can_roundtrip);
  RUN_TEST(test_ubx_navpvt);
  RUN_TEST(test_valset);
  RUN_TEST(test_local_frame);
  RUN_TEST(test_swing_heading_gyro);
  RUN_TEST(test_swing_heading_no_gyro);
  RUN_TEST(test_pose_and_design);
  RUN_TEST(test_tilted_antenna_elevation);
  return UNITY_END();
}
