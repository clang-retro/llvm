// The output routines of the SH-5 ABI test. They use the write system call
// of the GNU SH-5 simulator (sys_write in crt0.s), because the test has no
// C library.

extern int sys_write(int, const char *, int);

/// Write the 8 hexadecimal digits of V and a new line to the standard
/// output.
void puthex(unsigned v) {
  char b[9];
  int i;
  for (i = 7; i >= 0; i--) {
    b[i] = "0123456789abcdef"[v & 15];
    v >>= 4;
  }
  b[8] = '\n';
  sys_write(1, b, 9);
}

/// Write the string S to the standard output.
void putstr(const char *s) {
  int n = 0;
  while (s[n])
    n++;
  sys_write(1, s, n);
}

/// Copy N bytes from S to D. GCC calls memcpy to copy structures.
void *memcpy(void *d, const void *s, unsigned n) {
  char *p = d;
  const char *q = s;
  while (n--)
    *p++ = *q++;
  return d;
}
