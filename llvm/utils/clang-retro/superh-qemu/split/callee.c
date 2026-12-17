#include "abi.h"
struct S1 r1(int x) { struct S1 s = {x}; return s; }
struct S2 r2(int x) { struct S2 s = {x}; return s; }
struct S3 r3(int x) { struct S3 s = {x, x + 1, x + 2}; return s; }
struct S8 r8(int x) { struct S8 s = {x, x * 2}; return s; }
struct S12 r12(int x) { struct S12 s = {x, x * 2, x * 3}; return s; }
struct S20 r20(int x) { struct S20 s; for (int i = 0; i < 5; i++) s.a[i] = x + i; return s; }
struct F1 rf1(float x) { struct F1 s = {x * 2}; return s; }
struct D1 rd1(double x) { struct D1 s = {x * 3}; return s; }
struct F2 rf2(float a, float b) { struct F2 s = {a + 1, b + 2}; return s; }
_Complex float rcf(float a, float b) { return a + b * I; }
_Complex double rcd(double a, double b) { return a + b * I; }
long long rll(long long x) { return x * 3 + 0x100000001LL; }
long a1(struct S1 a, struct S4 b, struct S8 c) { return a.c + b.a * 10 + c.a * 100 + c.b * 1000; }
long a12(int p, struct S12 s, int q) { return p + s.a * 10 + s.b * 100 + s.c * 1000 + q * 10000; }
long a20(struct S20 s, int q) { long r = q; for (int i = 0; i < 5; i++) r = r * 7 + s.a[i]; return r; }
double af(struct F1 a, struct D1 b, float c, double d, float e) { return a.f + b.d * 10 + c * 100 + d * 1000 + e * 10000; }
long ac(char a, short b, unsigned char c, signed char d) { return a + b * 1000L + c * 100000L + d; }
double mix(int a, float b, double c, int d, float e, double f, float g, long long h, float i, double j) {
  return a + b * 2 + c * 3 + d * 4 + e * 5 + f * 6 + g * 7 + h * 8 + i * 9 + j * 10;
}
double many(double a, double b, double c, double d, double e, float f, float g, float h) {
  return a + b * 2 + c * 3 + d * 4 + e * 5 + f * 6 + g * 7 + h * 8;
}
long sfi(struct FI a, struct F2 b, int c) { return (long)(a.f * 10) + a.i * 100 + (long)(b.a * 1000 + b.b * 10000) + c; }
double vsum(int n, ...) {
  va_list ap; va_start(ap, n); double s = 0;
  for (int i = 0; i < n; i++) s = s * 2 + va_arg(ap, double);
  va_end(ap); return s;
}
double vmix(const char *fmt, ...) {
  va_list ap; va_start(ap, fmt); double s = 0;
  for (; *fmt; fmt++) {
    switch (*fmt) {
    case 'i': s = s * 3 + va_arg(ap, int); break;
    case 'd': s = s * 3 + va_arg(ap, double); break;
    case 'l': s = s * 3 + va_arg(ap, long long); break;
    case 's': { struct S12 t = va_arg(ap, struct S12); s = s * 3 + t.a + t.b * 2 + t.c * 4; break; }
    case 'f': { struct F1 t = va_arg(ap, struct F1); s = s * 3 + t.f; break; }
    }
  }
  va_end(ap); return s;
}
