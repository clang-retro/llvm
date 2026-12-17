#include <stdio.h>
#include <string.h>
struct S { char c; short s; int i; long long ll; char name[10]; };
__attribute__((noinline)) struct S mk(int k) { struct S s; memset(&s, 0, sizeof s); s.c = k; s.s = k * 3; s.i = k * 1000; s.ll = (long long)k << 40; strcpy(s.name, "abc"); s.name[3] = '0' + k % 10; return s; }
__attribute__((noinline)) int sum_s(struct S s) { return s.c + s.s + s.i + (int)(s.ll >> 40) + s.name[3]; }
__attribute__((noinline)) int many(int a, int b, int c, int d, int e, int f, int g, int h, int i) { return a + 2*b + 3*c + 4*d + 5*e + 6*f + 7*g + 8*h + 9*i; }
__attribute__((noinline)) int sw(int x) { switch (x) { case 0: return 10; case 1: return 22; case 2: return 37; case 3: return 41; case 5: return 59; case 8: return 83; case 13: return 131; default: return -1; } }
static int fib(int n) { return n < 2 ? n : fib(n - 1) + fib(n - 2); }
static int (*fp)(int) = sw;
int main(void) {
  unsigned acc = 0;
  for (int k = 0; k < 20; k++) acc = acc * 33 + sum_s(mk(k));
  acc = acc * 33 + many(1, 2, 3, 4, 5, 6, 7, 8, 9);
  for (int k = -2; k < 16; k++) acc = acc * 33 + sw(k) + fp(k);
  acc = acc * 33 + fib(20);
  char buf[64]; int n = 0;
  for (const char *p = "The quick brown fox"; *p; p++) if (*p != ' ') buf[n++] = *p ^ 0x20;
  buf[n] = 0;
  printf("control %08x %s\n", acc, buf);
  return 0;
}
