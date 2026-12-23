// sqrt for the SH-5 test programs with no FPU (-m5-32media-nofpu). There,
// fp.c calls sqrt, and the programs link no C library. The function works
// on the bits only (no floating-point operation), so GCC and clang give the
// same result. It rounds to nearest, as the FPU does. It supports the
// numbers that fp.c gives it: zero and positive normal numbers.

/// Return the square root of x, rounded to nearest.
double sqrt(double x) {
  union {
    double d;
    unsigned long long u;
  } v;
  v.d = x;
  if (v.u == 0)
    return x;
  int e = (int)(v.u >> 52) - 1023;
  unsigned long long m = (v.u & ((1ULL << 52) - 1)) | (1ULL << 52);
  // Make the exponent even. Then sqrt(x) = sqrt(m * 2^-52) * 2^(e/2).
  if (e & 1) {
    m <<= 1;
    e--;
  }
  // Compute 54 bits of q = sqrt(m * 2^54), one bit for each pair of bits of
  // the radicand, from the top pair (index 53) down. The radicand pairs
  // with an index below 27 are zero.
  unsigned long long q = 0, r = 0;
  for (int k = 53; k >= 0; k--) {
    unsigned long long pair = k >= 27 ? (m >> (2 * k - 54)) & 3 : 0;
    r = (r << 2) | pair;
    unsigned long long t = (q << 2) | 1;
    if (r >= t) {
      r -= t;
      q = (q << 1) | 1;
    } else {
      q <<= 1;
    }
  }
  // q has one bit more than the result. Round to nearest (a square root is
  // never exactly halfway). A carry into bit 53 raises the exponent.
  q = (q >> 1) + (q & 1);
  v.u = ((unsigned long long)(e / 2 + 1023) << 52) + q - (1ULL << 52);
  return v.d;
}
