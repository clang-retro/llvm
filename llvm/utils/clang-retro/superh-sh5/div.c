// The integer division test of the SH-5 SHmedia code generation. It prints
// the quotients and the remainders of 32-bit and 64-bit divisions, signed
// and unsigned. run.sh builds it with GCC and with clang and compares the
// output. The 64-bit divisions call the compiler-rt routines (__divdi3,
// __udivdi3, __moddi3, __umoddi3), which run.sh builds in SHmedia mode.
// "volatile" keeps the compilers from folding the operations.

void puthex(unsigned v);

volatile int si[] = {0, 1, -1, 7, -7, 100, -100, 123456789, -987654321,
                     0x7fffffff, -2147483647 - 1, 65536, 3};
volatile unsigned ui[] = {0, 1, 2, 7, 100, 0x80000000u, 0xffffffffu,
                          0xfffffffeu, 123456789u, 4000000000u, 65535u};
volatile long long sl[] = {0, 1, -1, 7, -7, 0x123456789abcdefLL,
                           -0x7edcba9876543210LL, 4294967296LL, -3,
                           0x7fffffffffffffffLL};
volatile unsigned long long ul[] = {1, 2, 7, 0xffffffffffffffffULL,
                                    0x8000000000000000ULL, 4294967295ULL,
                                    0x123456789abcdefULL, 10};

/// Print a 64-bit value (high word first).
static void p64(unsigned long long v) {
  puthex((unsigned)(v >> 32));
  puthex((unsigned)v);
}

/// Divide each pair of the arrays (no division by zero, and no overflow
/// of the most negative value divided by -1).
int main(void) {
  for (unsigned i = 0; i < sizeof(si) / sizeof(si[0]); i++)
    for (unsigned j = 0; j < sizeof(si) / sizeof(si[0]); j++) {
      int a = si[i], b = si[j];
      if (b == 0 || (a == -2147483647 - 1 && b == -1))
        continue;
      puthex(a / b);
      puthex(a % b);
    }
  for (unsigned i = 0; i < sizeof(ui) / sizeof(ui[0]); i++)
    for (unsigned j = 0; j < sizeof(ui) / sizeof(ui[0]); j++) {
      unsigned a = ui[i], b = ui[j];
      if (b == 0)
        continue;
      puthex(a / b);
      puthex(a % b);
    }
  for (unsigned i = 0; i < sizeof(sl) / sizeof(sl[0]); i++)
    for (unsigned j = 0; j < sizeof(sl) / sizeof(sl[0]); j++) {
      long long a = sl[i], b = sl[j];
      if (b == 0)
        continue;
      p64(a / b);
      p64(a % b);
    }
  for (unsigned i = 0; i < sizeof(ul) / sizeof(ul[0]); i++)
    for (unsigned j = 0; j < sizeof(ul) / sizeof(ul[0]); j++) {
      unsigned long long a = ul[i], b = ul[j];
      p64(a / b);
      p64(a % b);
    }
  // Division by constants (multiply by the reciprocal).
  for (unsigned i = 0; i < sizeof(si) / sizeof(si[0]); i++) {
    puthex(si[i] / 7);
    puthex(si[i] % 10);
    puthex(ui[i % 11] / 1000);
  }
  return 0;
}
