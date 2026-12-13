#include "Heading.h"
#include <math.h>

namespace grade {

static float wrapA(float a) {
  while (a > 3.14159265f) a -= 6.28318531f;
  while (a <= -3.14159265f) a += 6.28318531f;
  return a;
}

// Solve the n x n system M x = v (n <= 4), Gaussian elimination with pivoting.
static bool solveN(double M[4][4], double v[4], int n, double x[4]) {
  for (int c = 0; c < n; c++) {
    int p = c;
    for (int r = c + 1; r < n; r++)
      if (fabs(M[r][c]) > fabs(M[p][c])) p = r;
    if (fabs(M[p][c]) < 1e-9) return false;
    if (p != c) {
      for (int k = 0; k < n; k++) {
        double t = M[c][k];
        M[c][k] = M[p][k];
        M[p][k] = t;
      }
      double t = v[c];
      v[c] = v[p];
      v[p] = t;
    }
    for (int r = c + 1; r < n; r++) {
      double f = M[r][c] / M[c][c];
      for (int k = c; k < n; k++) M[r][k] -= f * M[c][k];
      v[r] -= f * v[c];
    }
  }
  for (int r = n - 1; r >= 0; r--) {
    double s = v[r];
    for (int k = r + 1; k < n; k++) s -= M[r][k] * x[k];
    x[r] = s / M[r][r];
  }
  return true;
}

void SwingHeading::reset() {
  state = LEARNING;
  count_ = 0;
  bad_ = 0;
  psi_ = 0;
  arcDeg = 0;
  coastSec = 0;
  haveHeading_ = false;
}

void SwingHeading::gyro(float dpsi, float dt) {
  psi_ += dpsi;
  if (haveHeading_) heading = wrapA(heading + dpsi);
  if (state == COASTING) coastSec += dt;
}

void SwingHeading::push(const Sample& s) {
  if (count_ >= kMax) dropOldest(kMax / 4);
  buf_[count_++] = s;
}

void SwingHeading::dropOldest(int k) {
  if (k >= count_) {
    count_ = 0;
    return;
  }
  for (int i = k; i < count_; i++) buf_[i - k] = buf_[i];
  count_ -= k;
}

void SwingHeading::fix(float e, float n, float hx, float hy, float dt, bool hasGyro) {
  float lever = hypotf(hx, hy);
  if (lever < minLever) return;  // antenna too close to the swing centre to see heading

  if (state == LOCKED) {
    float c = cosf(heading), s = sinf(heading);
    float pe = centerE + c * hx - s * hy, pn = centerN + s * hx + c * hy;
    float err = hypotf(e - pe, n - pn);
    // A heading error also moves the prediction, so only call it "moved" if the
    // fix is off the circle radially or by a lot.
    float radial = fabsf(hypotf(e - centerE, n - centerN) - lever);
    if (radial > lostDist || err > 3 * lostDist) {
      if (++bad_ >= lostCount) {
        state = COASTING;
        coastSec = 0;
        count_ = 0;
        bad_ = 0;
      }
      return;
    }
    bad_ = 0;
    float meas = atan2f(n - centerN, e - centerE) - atan2f(hy, hx);
    float tau = hasGyro ? fuseTau : 0.3f;
    float k = dt / (tau + dt);
    heading = wrapA(heading + wrapA(meas - heading) * k);
    return;
  }

  // Learning (first time) or coasting (machine moved): collect and try to fit.
  push({e, n, hx, hy, psi_});
  bool ok = hasGyro ? tryLearnGyro() : tryLearnCircle(lever);
  if (ok) {
    state = LOCKED;
    haveHeading_ = true;
    bad_ = 0;
    count_ = 0;
    coastSec = 0;
  }
}

bool SwingHeading::tryLearnGyro() {
  if (count_ < 20) return false;
  float pmin = buf_[0].psi, pmax = pmin;
  for (int i = 1; i < count_; i++) {
    if (buf_[i].psi < pmin) pmin = buf_[i].psi;
    if (buf_[i].psi > pmax) pmax = buf_[i].psi;
  }
  arcDeg = (pmax - pmin) * 57.2957795f;
  if (arcDeg < minArcDeg) return false;

  double em = 0, nm = 0;
  for (int i = 0; i < count_; i++) {
    em += buf_[i].e;
    nm += buf_[i].n;
  }
  em /= count_;
  nm /= count_;

  // Unknowns x = [Cx, Cy, c, s];  rows: [1 0 ax -ay] = e ; [0 1 ay ax] = n
  double M[4][4] = {}, v[4] = {}, x[4];
  for (int i = 0; i < count_; i++) {
    const Sample& S = buf_[i];
    double cp = cos(S.psi), sp = sin(S.psi);
    double ax = cp * S.hx - sp * S.hy, ay = sp * S.hx + cp * S.hy;
    double r1[4] = {1, 0, ax, -ay}, r2[4] = {0, 1, ay, ax};
    double b1 = S.e - em, b2 = S.n - nm;
    for (int a = 0; a < 4; a++) {
      for (int b = 0; b < 4; b++) M[a][b] += r1[a] * r1[b] + r2[a] * r2[b];
      v[a] += r1[a] * b1 + r2[a] * b2;
    }
  }
  if (!solveN(M, v, 4, x)) return false;
  double scale = hypot(x[2], x[3]);
  if (fabs(scale - 1.0) > 0.15) {  // lever arm doesn't match: probably tracked during the swing
    dropOldest(count_ / 2);
    return false;
  }
  double c = x[2] / scale, s = x[3] / scale, ss = 0;
  for (int i = 0; i < count_; i++) {
    const Sample& S = buf_[i];
    double cp = cos(S.psi), sp = sin(S.psi);
    double ax = cp * S.hx - sp * S.hy, ay = sp * S.hx + cp * S.hy;
    double de = x[0] + c * ax - s * ay - (S.e - em), dn = x[1] + s * ax + c * ay - (S.n - nm);
    ss += de * de + dn * dn;
  }
  resid = (float)sqrt(ss / count_);
  if (resid > maxResid) {
    dropOldest(count_ / 2);
    return false;
  }
  centerE = (float)(x[0] + em);
  centerN = (float)(x[1] + nm);
  heading = wrapA((float)atan2(s, c) + psi_);
  return true;
}

bool SwingHeading::tryLearnCircle(float lever) {
  if (count_ < 20) return false;
  double em = 0, nm = 0;
  for (int i = 0; i < count_; i++) {
    em += buf_[i].e;
    nm += buf_[i].n;
  }
  em /= count_;
  nm /= count_;
  // Kasa fit: x^2 + y^2 + D x + E y + F = 0
  double M[4][4] = {}, v[4] = {}, x[4];
  for (int i = 0; i < count_; i++) {
    double px = buf_[i].e - em, py = buf_[i].n - nm;
    double r[3] = {px, py, 1}, b = -(px * px + py * py);
    for (int a = 0; a < 3; a++) {
      for (int k = 0; k < 3; k++) M[a][k] += r[a] * r[k];
      v[a] += r[a] * b;
    }
  }
  if (!solveN(M, v, 3, x)) return false;
  double cx = -x[0] / 2, cy = -x[1] / 2, rr = cx * cx + cy * cy - x[2];
  if (rr <= 0) return false;
  double rad = sqrt(rr);

  // Swing arc covered (angles around the centre, unwrapped in time order)
  double prev = atan2(buf_[0].n - nm - cy, buf_[0].e - em - cx), acc = 0, amin = 0, amax = 0, ss = 0;
  for (int i = 0; i < count_; i++) {
    double px = buf_[i].e - em - cx, py = buf_[i].n - nm - cy;
    double a = atan2(py, px), d = a - prev;
    while (d > 3.14159265) d -= 6.28318531;
    while (d < -3.14159265) d += 6.28318531;
    acc += d;
    prev = a;
    if (acc < amin) amin = acc;
    if (acc > amax) amax = acc;
    double dr = hypot(px, py) - rad;
    ss += dr * dr;
  }
  arcDeg = (float)((amax - amin) * 57.2957795);
  if (arcDeg < minArcDeg) return false;
  resid = (float)sqrt(ss / count_);
  if (fabs(rad - lever) > 0.15 * lever || resid > maxResid) {
    dropOldest(count_ / 2);
    return false;
  }
  centerE = (float)(cx + em);
  centerN = (float)(cy + nm);
  const Sample& L = buf_[count_ - 1];
  heading = wrapA(atan2f(L.n - centerN, L.e - centerE) - atan2f(L.hy, L.hx));
  return true;
}

}  // namespace grade
