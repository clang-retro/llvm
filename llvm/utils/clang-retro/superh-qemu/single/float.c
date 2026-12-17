#include <stdio.h>
#define N(x) ((volatile __typeof__(x))(x))
__attribute__((noinline)) float f2(float a, float b) { return a * b - a / b + 1.0f; }
__attribute__((noinline)) float fmix(int i, float a, double d, float b) { return a + b + i + (float)d; }
__attribute__((noinline)) double d2(double a, double b) { return a * b - a / b + 1.0; }
__attribute__((noinline)) int cmpf(float a, float b) { return (a < b) + 2 * (a <= b) + 4 * (a == b) + 8 * (a != b) + 16 * (a > b) + 32 * (a >= b); }
__attribute__((noinline)) int cmpd(double a, double b) { return (a < b) + 2 * (a <= b) + 4 * (a == b) + 8 * (a != b) + 16 * (a > b) + 32 * (a >= b); }
int main(void) {
  float fv[] = {0.0f, 1.0f, -1.5f, 3.25f, 1e10f, -1e-10f, 0.0f / 0.0f};
  double dv[] = {0.0, 1.0, -1.5, 3.25, 1e100, -1e-100, 0.0 / 0.0};
  unsigned acc = 0;
  for (int i = 0; i < 7; i++) for (int j = 0; j < 7; j++) {
    acc = acc * 33 + cmpf(N(fv[i]), N(fv[j])); acc = acc * 33 + cmpd(N(dv[i]), N(dv[j]));
  }
  printf("float %08x %.6g %.6g %.12g %d %d %u %.6g %.12g\n", acc, (double)f2(N(3.0f), N(7.0f)), (double)fmix(N(3), N(1.25f), N(2.5), N(-0.5f)), d2(N(3.0), N(7.0)),
         (int)N(-3.75f), (int)N(1e9), (unsigned)N(3e9), (double)(float)N(123456789), (double)N(-987654321));
  return 0;
}
