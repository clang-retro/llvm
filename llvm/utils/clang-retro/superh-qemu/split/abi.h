#include <complex.h>
#include <stdarg.h>
struct S1 {
  char c;
};
struct S2 {
  short a;
};
struct S3 {
  char a, b, c;
};
struct S4 {
  int a;
};
struct S8 {
  int a, b;
};
struct S12 {
  int a, b, c;
};
struct S20 {
  int a[5];
};
struct F1 {
  float f;
};
struct D1 {
  double d;
};
struct F2 {
  float a, b;
};
struct FI {
  float f;
  int i;
};
struct S1 r1(int);
struct S2 r2(int);
struct S3 r3(int);
struct S8 r8(int);
struct S12 r12(int);
struct S20 r20(int);
struct F1 rf1(float);
struct D1 rd1(double);
struct F2 rf2(float, float);
_Complex float rcf(float, float);
_Complex double rcd(double, double);
long long rll(long long);
long a1(struct S1, struct S4, struct S8);
long a12(int, struct S12, int);
long a20(struct S20, int);
double af(struct F1, struct D1, float, double, float);
long ac(char, short, unsigned char, signed char);
double mix(int, float, double, int, float, double, float, long long, float,
           double);
double many(double, double, double, double, double, float, float, float);
long sfi(struct FI, struct F2, int);
double vsum(int n, ...);
double vmix(const char *fmt, ...);
