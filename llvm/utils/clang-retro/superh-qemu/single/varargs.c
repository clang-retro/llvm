#include <stdio.h>
#include <stdarg.h>
__attribute__((noinline)) int vsum(int n, ...) { va_list ap; va_start(ap, n); int s = 0; for (int i = 0; i < n; i++) s += va_arg(ap, int) * (i + 1); va_end(ap); return s; }
__attribute__((noinline)) long long vmix(int n, ...) { va_list ap; va_start(ap, n); long long s = 0; for (int i = 0; i < n; i++) { if (i & 1) s += va_arg(ap, long long); else s += va_arg(ap, int); } va_end(ap); return s; }
__attribute__((noinline)) double vdbl(int n, ...) { va_list ap; va_start(ap, n); double s = 0; for (int i = 0; i < n; i++) s += va_arg(ap, double); va_end(ap); return s; }
int main(void) {
  char buf[128];
  snprintf(buf, sizeof buf, "%d %s %lld %c", 7, "x", 1LL << 40, 'z');
  printf("varargs %d %lld %g %s\n", vsum(9, 1, 2, 3, 4, 5, 6, 7, 8, 9), vmix(5, 1, 2LL << 33, 3, 4LL, 5), vdbl(4, 1.5, 2.25, -3.0, 1e10), buf);
  return 0;
}
