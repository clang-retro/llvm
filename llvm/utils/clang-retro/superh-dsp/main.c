// SH-DSP test program for run.sh. It calls dsp_mac (dsp.s) and prints the
// results. run.sh compares the output with expected.txt.
#include <stdio.h>

int dsp_mac(const short *x, const short *y, int *out);

/// Calls dsp_mac with fixed data and prints the four results and the
/// number of loop iterations. The ninth element of each array is not used,
/// but the loop reads it.
int main(void) {
  static short x[9] = {100, 200, 300, 400, -500, 600, 700, 800};
  static short y[9] = {3, 5, 7, 11, 13, 17, 19, 23};
  int out[4] = {0};
  int r = dsp_mac(x, y, out);
  printf("%d %d %d %d %d\n", out[0], out[1], out[2], out[3], r);
  return 0;
}
