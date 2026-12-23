// The function pointer test of the SH-5 mixed-mode calls. ptr-main.c calls
// the functions of ptr-lib.c directly and through pointers. run.sh (MODE=mixed)
// builds one file in SHmedia mode and the other in SHcompact mode.

void puthex(unsigned v);
typedef long long (*fn)(int, double, long long, int);
long long cf(int a, double d, long long l, int b);
fn get_cf(void);
/// Call f with arguments of four types.
int callback(fn f) { return (int)f(3, 2.5, 0x100000000LL, 7); }
/// Print the results of the direct and the indirect calls.
int main(void) {
  puthex((unsigned)cf(1, 1.5, 5, 2));
  puthex((unsigned)get_cf()(2, 0.5, 9, 3));
  puthex(callback(get_cf()));
  puthex(callback(cf));
  return 0;
}
