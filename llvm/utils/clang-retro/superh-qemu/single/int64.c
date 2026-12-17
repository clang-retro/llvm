#include <stdio.h>
#include <stdint.h>
#define N(x) ((volatile __typeof__(x))(x))
static int64_t vals[] = {0, 1, -1, 2, -3, 1000000007LL, -1000000007LL, 0x7fffffffLL, 0x80000000LL, -0x80000000LL, 0xffffffffLL, 0x100000000LL, 0x123456789abcdefLL, INT64_MAX, INT64_MIN};
#define NV (int)(sizeof vals / sizeof vals[0])
__attribute__((noinline)) uint64_t h(uint64_t a, uint64_t x) { return a * 1099511628211ULL + x; }
int main(void) {
  uint64_t acc = 0;
  for (int i = 0; i < NV; i++)
    for (int j = 0; j < NV; j++) {
      int64_t a = N(vals[i]), b = N(vals[j]);
      uint64_t ua = a, ub = b;
      acc = h(acc, a + b); acc = h(acc, a - b); acc = h(acc, a * b);
      acc = h(acc, a & b); acc = h(acc, a | b); acc = h(acc, a ^ b);
      acc = h(acc, a < b); acc = h(acc, a <= b); acc = h(acc, a == b);
      acc = h(acc, ua < ub); acc = h(acc, ua >= ub);
      acc = h(acc, a < b ? a : b);
      if (b != 0 && !(a == INT64_MIN && b == -1)) { acc = h(acc, a / b); acc = h(acc, a % b); }
      if (ub != 0) { acc = h(acc, ua / ub); acc = h(acc, ua % ub); }
      unsigned s = ub & 63;
      acc = h(acc, ua << s); acc = h(acc, ua >> s); acc = h(acc, (uint64_t)(a >> s));
      acc = h(acc, (int64_t)(int32_t)a); acc = h(acc, (uint64_t)(uint32_t)a);
    }
  printf("int64 %016llx\n", (unsigned long long)acc);
  return 0;
}
