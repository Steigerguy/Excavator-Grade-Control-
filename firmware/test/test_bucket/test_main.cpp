// Bucket profiles and tilt-sensor auto-switching:  pio test -e native
#include <unity.h>
#include <Bucket.h>

using namespace grade;

void setUp() {}
void tearDown() {}

// Two plain buckets and a tilt bucket, made the way the tablet does it.
static void makeSet(BucketSet& s, Geometry& g) {
  g = Geometry();
  g.bucketMode = BUCKET_LINKAGE;
  s = BucketSet();
  captureBucket(g, s.p[0]);
  strcpy(s.p[0].name, "Dig 600");
  s.select(0, g);

  g.bucketTipLen = 0.80f;
  g.bucketWidth = 1.20f;
  g.tipFromADDeg = 110.0f;
  s.add("Ditch 1200", g);

  g.bucketTipLen = 0.85f;
  g.bucketWidth = 1.00f;
  g.tiltEnabled = true;
  g.tiltZeroDeg = 1.5f;
  s.add("Tilt 1000", g);
}

void test_select_applies_and_keeps_guide_sensor() {
  BucketSet s;
  Geometry g;
  makeSet(s, g);
  TEST_ASSERT_EQUAL(3, s.count);
  TEST_ASSERT_EQUAL(2, s.active);

  // the guide-link sensor (bucket role in linkage mode) is machine property
  g.bucketMount.offsetDeg = 2.5f;
  s.select(1, g);
  TEST_ASSERT_EQUAL_FLOAT(0.80f, g.bucketTipLen);
  TEST_ASSERT_EQUAL_FLOAT(1.20f, g.bucketWidth);
  TEST_ASSERT_EQUAL_FLOAT(110.0f, g.tipFromADDeg);
  TEST_ASSERT_FALSE(g.tiltEnabled);
  TEST_ASSERT_EQUAL_FLOAT(2.5f, g.bucketMount.offsetDeg);

  s.select(2, g);
  TEST_ASSERT_TRUE(g.tiltEnabled);
  TEST_ASSERT_EQUAL_FLOAT(1.5f, g.tiltZeroDeg);

  // direct mode: the sensor rides on the bucket, so its trim is per bucket
  g.bucketMode = BUCKET_DIRECT;
  g.bucketMount.offsetDeg = -4.0f;
  captureBucket(g, s.p[2]);
  s.select(0, g);
  TEST_ASSERT_EQUAL_FLOAT(0.0f, g.bucketMount.offsetDeg);
  s.select(2, g);
  TEST_ASSERT_EQUAL_FLOAT(-4.0f, g.bucketMount.offsetDeg);
}

void test_remove_keeps_indexes() {
  BucketSet s;
  Geometry g;
  makeSet(s, g);
  s.select(1, g);  // lastPlain = 1
  TEST_ASSERT_TRUE(s.remove(0, g));
  TEST_ASSERT_EQUAL(2, s.count);
  TEST_ASSERT_EQUAL(0, s.active);  // "Ditch" moved from 1 to 0
  TEST_ASSERT_EQUAL_STRING("Ditch 1200", s.p[s.active].name);
  TEST_ASSERT_EQUAL(0, s.find(false));
  TEST_ASSERT_EQUAL(1, s.find(true));
  TEST_ASSERT_TRUE(s.remove(0, g));
  TEST_ASSERT_FALSE(s.remove(0, g));  // never remove the last one
}

void test_auto_switch() {
  BucketSet s;
  Geometry g;
  makeSet(s, g);
  s.select(1, g);  // working with the ditching bucket
  BucketAuto a;
  uint32_t t = 0;
  // start-up without the tilt sensor: already plain, nothing happens
  for (; t < 5000; t += 50) TEST_ASSERT_EQUAL(BucketAuto::NONE, a.update(s, g, false, t));

  // tilt bucket goes on: switches after 1.5 s of steady data, not before
  int ev = BucketAuto::NONE;
  uint32_t t0 = t;
  for (; t < t0 + 1400; t += 50) TEST_ASSERT_EQUAL(BucketAuto::NONE, a.update(s, g, true, t));
  for (; t < t0 + 1600 && ev == BucketAuto::NONE; t += 50) ev = a.update(s, g, true, t);
  TEST_ASSERT_EQUAL(BucketAuto::TILT_ON, ev);
  TEST_ASSERT_EQUAL_STRING("Tilt 1000", s.p[s.active].name);
  TEST_ASSERT_TRUE(g.tiltEnabled);

  // a 1 s dropout (loose plug) changes nothing
  t0 = t;
  for (; t < t0 + 1000; t += 50) TEST_ASSERT_EQUAL(BucketAuto::NONE, a.update(s, g, false, t));
  for (; t < t0 + 3000; t += 50) TEST_ASSERT_EQUAL(BucketAuto::NONE, a.update(s, g, true, t));
  TEST_ASSERT_TRUE(g.tiltEnabled);

  // bucket off: back to the last plain bucket (the ditching one), operator asked
  ev = BucketAuto::NONE;
  t0 = t;
  for (; t < t0 + 3200 && ev == BucketAuto::NONE; t += 50) ev = a.update(s, g, false, t);
  TEST_ASSERT_EQUAL(BucketAuto::TILT_OFF, ev);
  TEST_ASSERT_EQUAL_STRING("Ditch 1200", s.p[s.active].name);
  TEST_ASSERT_FALSE(g.tiltEnabled);

  // operator picks the dig bucket by hand: auto leaves it alone
  s.select(0, g);
  for (t0 = t; t < t0 + 10000; t += 50) TEST_ASSERT_EQUAL(BucketAuto::NONE, a.update(s, g, false, t));
  TEST_ASSERT_EQUAL_STRING("Dig 600", s.p[s.active].name);
}

void test_startup_with_tilt_profile_but_no_sensor() {
  BucketSet s;
  Geometry g;
  makeSet(s, g);  // tilt profile active (bucket was swapped with the power off)
  BucketAuto a;
  int ev = BucketAuto::NONE;
  uint32_t t = 0;
  for (; t < 4000 && ev == BucketAuto::NONE; t += 50) ev = a.update(s, g, false, t);
  TEST_ASSERT_EQUAL(BucketAuto::TILT_OFF, ev);
  TEST_ASSERT_FALSE(g.tiltEnabled);
}

void test_no_matching_profile() {
  BucketSet s;
  Geometry g;
  g = Geometry();
  captureBucket(g, s.p[0]);  // one plain bucket only
  s.select(0, g);
  BucketAuto a;
  int ev = BucketAuto::NONE;
  for (uint32_t t = 0; t < 3000 && ev == BucketAuto::NONE; t += 50) ev = a.update(s, g, true, t);
  TEST_ASSERT_EQUAL(BucketAuto::TILT_ON_NONE, ev);
  TEST_ASSERT_EQUAL(0, s.active);
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_select_applies_and_keeps_guide_sensor);
  RUN_TEST(test_remove_keeps_indexes);
  RUN_TEST(test_auto_switch);
  RUN_TEST(test_startup_with_tilt_profile_but_no_sensor);
  RUN_TEST(test_no_matching_profile);
  return UNITY_END();
}
