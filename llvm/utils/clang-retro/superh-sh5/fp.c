// The floating-point test of the SH-5 SHmedia code generation. It prints
// the bits of the results of arithmetic, conversions, compares and selects.
// run.sh builds it with GCC and with clang and compares the output.
// "volatile" keeps the compilers from folding the operations.

void puthex(unsigned v);

/// Print the bits of a float.
static void pf(float f) {
  union { float f; unsigned u; } x;
  x.f = f;
  puthex(x.u);
}

/// Print the bits of a double (high word first).
static void pd(double d) {
  union { double d; unsigned long long u; } x;
  x.d = d;
  puthex((unsigned)(x.u >> 32));
  puthex((unsigned)x.u);
}

volatile float vf[] = {1.5f, -2.25f, 3.0e10f, -0.0f, 7.0f, 1.0e-30f};
volatile double vd[] = {2.5, -1.0e100, 4294967295.0, 0.1, -7.75, 1.0e-300};
volatile int vi[] = {-5, 123456789, 0x7fffffff, -2147483647 - 1};
volatile unsigned vu[] = {0x80000000u, 0xffffffffu, 3u};
volatile long long vl[] = {-9000000000LL, 0x123456789abcdefLL, 1LL};

/// Do the arithmetic of two floats.
float farith(float a, float b) { return (a + b) * (a - b) / (b + 1.0f); }

/// Do the arithmetic of two doubles.
double darith(double a, double b) { return (a * b - a) / (a + b) + 0.5; }

/// Return a bit mask of the compares of a and b.
unsigned dcmp(double a, double b) {
  return (a < b) | (a <= b) << 1 | (a > b) << 2 | (a >= b) << 3 |
         (a == b) << 4 | (a != b) << 5 | __builtin_isunordered(a, b) << 6 |
         __builtin_isless(a, b) << 7 | !(a < b) << 8;
}

/// Select one of two values with a float compare.
float fsel(float a, float b, float x, float y) { return a > b ? x : y; }

/// Sum the floats with a loop and a mixed-type expression.
double sum(volatile float *p, int n, double scale) {
  double s = 0;
  for (int i = 0; i < n; i++)
    if (p[i] > -1.0e20f)
      s += p[i] * scale + i;
  return s;
}

int main(void) {
  for (int i = 0; i < 5; i++)
    pf(farith(vf[i], vf[i + 1]));
  for (int i = 0; i < 5; i++)
    pd(darith(vd[i], vd[i + 1]));
  for (int i = 0; i < 6; i++) {
    pf(-vf[i]);
    pf(__builtin_fabsf(vf[i]));
    pd(__builtin_sqrt(vd[i] < 0 ? -vd[i] : vd[i]));
    pd(vf[i]);
    pf(vd[i]);
  }
  for (int i = 0; i < 4; i++) {
    pf(vi[i]);
    pd(vi[i]);
  }
  for (int i = 0; i < 3; i++) {
    pf(vu[i]);
    pd(vu[i]);
    pd(vl[i]);
    pf(vl[i]);
  }
  for (int i = 0; i < 6; i++) {
    double d = vd[i] / 1.0e90;
    puthex((int)vf[i] < 0 ? 0 : (int)vf[i]);
    puthex((unsigned)(vd[2] * 0.5));
    puthex((int)(d > 1.0e9 || d < -1.0e9 ? 0 : d));
    puthex((unsigned)(long long)(vf[4] * 1.0e6f));
  }
  double nan = vd[0] - vd[0];
  nan = nan / nan;
  for (int i = 0; i < 6; i++) {
    puthex(dcmp(vd[i], vd[(i + 1) % 6]));
    puthex(dcmp(vd[i], vd[i]));
    puthex(dcmp(vd[i], nan));
    pf(fsel(vf[i], vf[(i + 2) % 6], vf[i], vf[(i + 3) % 6]));
  }
  pd(sum(vf, 6, 0.75));
  return 0;
}
