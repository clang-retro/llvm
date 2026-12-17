#include <stdio.h>
#include <limits.h>
#define N(x) ((volatile __typeof__(x))(x))
static int vals[] = {0, 1, -1, 2, -2, 3, 7, -7, 100, -100, 12345, -12345, 0x7fff, -0x8000, 0x12345678, INT_MAX, INT_MIN, 255, 256, 65535, 65536};
#define NV (int)(sizeof vals / sizeof vals[0])
__attribute__((noinline)) unsigned h(unsigned a, unsigned x) { return a * 31u + x; }
int main(void) {
  unsigned acc = 0;
  for (int i = 0; i < NV; i++)
    for (int j = 0; j < NV; j++) {
      int a = N(vals[i]), b = N(vals[j]);
      unsigned ua = a, ub = b;
      acc = h(acc, a + b); acc = h(acc, a - b); acc = h(acc, a * b);
      acc = h(acc, a & b); acc = h(acc, a | b); acc = h(acc, a ^ b);
      acc = h(acc, a < b); acc = h(acc, a <= b); acc = h(acc, a > b); acc = h(acc, a >= b);
      acc = h(acc, a == b); acc = h(acc, a != b);
      acc = h(acc, ua < ub); acc = h(acc, ua <= ub); acc = h(acc, ua > ub); acc = h(acc, ua >= ub);
      acc = h(acc, a < b ? a : b); acc = h(acc, ua > ub ? ua : ub);
      if (b != 0 && !(a == INT_MIN && b == -1)) {
        acc = h(acc, a / b); acc = h(acc, a % b);
      }
      if (ub != 0) { acc = h(acc, ua / ub); acc = h(acc, ua % ub); }
      unsigned s = ub & 31;
      acc = h(acc, ua << s); acc = h(acc, ua >> s); acc = h(acc, (unsigned)(a >> s));
      acc = h(acc, (ua << s) | (s ? ua >> (32 - s) : 0));
      acc = h(acc, (signed char)a); acc = h(acc, (unsigned char)a);
      acc = h(acc, (short)a); acc = h(acc, (unsigned short)a);
    }
  for (int s = 0; s < 32; s++) {
    unsigned v = N(0x89abcdefu); int w = N((int)0x89abcdef);
    acc = h(acc, v << s); acc = h(acc, v >> s); acc = h(acc, (unsigned)(w >> s));
  }
  acc = h(acc, N(5) << 3); acc = h(acc, 3 << N(5));
  printf("int32 %08x\n", acc);
  return 0;
}
