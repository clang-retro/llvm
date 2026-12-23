// The functions that ptr-main.c calls (refer to ptr-main.c).

typedef long long (*fn)(int, double, long long, int);
/// Mix the arguments into one value.
long long cf(int a, double d, long long l, int b) { return a * 100 + (int)(d * 10) + (l >> 32) * 1000 + (l & 0xff) * 10000 + b * 7; }
/// Return a pointer to cf.
fn get_cf(void) { return cf; }
