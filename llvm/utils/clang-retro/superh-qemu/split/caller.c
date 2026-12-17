#include <stdio.h>
#include "abi.h"
/* Print floating values as scaled integers. Then the test also runs
   without an FPU, where the C library (built for the FPU) cannot read a
   double argument of printf. */
#define G(x) ((long long)((x) * 1000))
int main(void) {
  struct S1 s1 = r1(5); struct S2 s2 = r2(-300); struct S3 s3 = r3(7);
  struct S8 s8 = r8(9); struct S12 s12 = r12(11); struct S20 s20 = r20(13);
  printf("r %d %d %d %d %d %d %d %d %d %d %d %d\n", s1.c, s2.a, s3.a, s3.b, s3.c, s8.a, s8.b, s12.a, s12.b, s12.c, s20.a[0], s20.a[4]);
  struct F1 f1 = rf1(1.5f); struct D1 d1 = rd1(2.25); struct F2 f2 = rf2(3.5f, 4.5f);
  _Complex float cf = rcf(1.25f, -2.5f); _Complex double cd = rcd(1e10, -3.75);
  printf("f %lld %lld %lld %lld %lld %lld %lld %lld\n", G(f1.f), G(d1.d), G(f2.a), G(f2.b), G(__real__ cf), G(__imag__ cf), G(__real__ cd), G(__imag__ cd));
  printf("ll %lld\n", rll(0x123456789LL));
  struct S1 a = {3}; struct S4 b = {4}; struct S8 c = {5, 6};
  struct S12 d = {1, 2, 3}; struct S20 e = {{1, 2, 3, 4, 5}};
  printf("a %ld %ld %ld\n", a1(a, b, c), a12(9, d, 8), a20(e, 2));
  struct F1 g = {0.5f}; struct D1 h = {0.25};
  printf("af %lld\n", G(af(g, h, 1.5f, 2.5, 3.5f)));
  printf("ac %ld\n", ac(-3, -1234, 250, -100));
  printf("mix %lld\n", G(mix(1, 2.5f, 3.25, 4, 5.5f, 6.75, 7.5f, 0x100000000LL, 9.5f, 10.25)));
  printf("many %lld\n", G(many(1, 2, 3, 4, 5, 6, 7, 8)));
  struct FI fi = {1.5f, 2}; struct F2 ff = {0.5f, 0.25f};
  printf("sfi %ld\n", sfi(fi, ff, 7));
  printf("vsum %lld %lld\n", G(vsum(3, 1.0, 2.0, 3.0)), G(vsum(9, 1.0, 2.0, 3.0, 4.0, 5.0, 6.0, 7.0, 8.0, 9.0)));
  printf("vmix %lld\n", G(vmix("idlsfid", 1, 2.5, 3LL, d, g, 4, 5.5)));
  return 0;
}
