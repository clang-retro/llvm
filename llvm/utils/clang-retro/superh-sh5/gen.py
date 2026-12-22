#!/usr/bin/env python3
"""Make an ABI test for the SH-5 SHcompact calling convention.

The script writes caller.c and callee.c to the folder that the first
argument names. callee.c has functions with many argument lists (integers,
small integers, pointers, floats and doubles, up to 16 arguments). Each
function returns a checksum of its arguments. caller.c calls each function
with known values and prints the results. When GCC and clang build the two
files in each mix, the output must be the same.

Only the types that the clang SHcompact back end supports are used: no
64-bit integers, structures or variable arguments.
"""

import os
import random
import sys

# The C type, the printf-free conversion of a value to unsigned, and a
# function that makes a literal for a seed.
TYPES = {
    'int': ('(unsigned)({v})', lambda r: str(r.randint(-100000, 100000))),
    'char': ('(unsigned)({v})', lambda r: str(r.randint(-128, 127))),
    'short': ('(unsigned)({v})', lambda r: str(r.randint(-32768, 32767))),
    'unsigned char': ('(unsigned)({v})', lambda r: str(r.randint(0, 255))),
    'float': ('(unsigned)(int)(({v}) * 16.0f)',
              lambda r: '%d.%02df' % (r.randint(-500, 500), r.randint(0, 99))),
    'double': ('(unsigned)(int)(({v}) * 64.0)',
               lambda r: '%d.%03d' % (r.randint(-9000, 9000), r.randint(0, 999))),
    'int *': ('(unsigned)(*({v}))', None),
}
RET_TYPES = ['int', 'char', 'short', 'unsigned char', 'float', 'double']


def double_in_gpr(args):
    """Return true if a double of the list goes in a general register.

    GCC passes such a double through a call trampoline, which clang does not
    support yet. The rules are the rules of analyzeSH5Arguments.
    """
    slot, fp, free_single = 0, 0, False
    for t in args:
        if t == 'float' and free_single:
            free_single = False
        elif t in ('float', 'double') and fp < 12:
            fp += 2
            free_single = t == 'float' and fp < 12
        elif t == 'double' and slot < 8:
            return True
        slot += 1
    return False


def make_functions(rng, count):
    """Return a list of (return type, argument types) pairs."""
    names = list(TYPES)
    weights = [4, 1, 1, 1, 3, 3, 1]
    funcs = []
    while len(funcs) < count:
        n = rng.randint(0, 16)
        args = rng.choices(names, weights, k=n)
        if not double_in_gpr(args):
            funcs.append((rng.choice(RET_TYPES), args))
    return funcs


def main():
    out = sys.argv[1]
    rng = random.Random(int(sys.argv[2]) if len(sys.argv) > 2 else 1)
    funcs = make_functions(rng, 120)
    proto = []
    callee = ['#include "abi.h"\n']
    caller = ['#include "abi.h"\n', 'void puthex(unsigned);\n',
              'int g[4] = {11, 22, 33, 44};\n', 'int main(void) {\n',
              '  unsigned s = 0;\n']
    for i, (ret, args) in enumerate(funcs):
        params = ', '.join('%s a%d' % (t, k) for k, t in enumerate(args))
        proto.append('%s f%d(%s);\n' % (ret, i, params or 'void'))
        # The checksum: each argument times a different odd number.
        terms = ['%s * %du' % (TYPES[t][0].format(v='a%d' % k), 2 * k + 3)
                 for k, t in enumerate(args)]
        body = ' + '.join(terms) if terms else '7u'
        callee.append('%s f%d(%s) {\n  unsigned h = %s;\n  return (%s)(h ^ (h >> 7));\n}\n'
                      % (ret, i, params or 'void', body, ret))
        vals = []
        for k, t in enumerate(args):
            vals.append('&g[%d]' % (k % 4) if t == 'int *' else TYPES[t][1](rng))
        call = 'f%d(%s)' % (i, ', '.join(vals))
        conv = TYPES[ret][0].format(v=call)
        caller.append('  puthex(%s);\n  s = s * 31 + %s;\n' % (conv, conv))
    caller.append('  puthex(s);\n  return 0;\n}\n')
    with open(os.path.join(out, 'abi.h'), 'w') as f:
        f.writelines(proto)
    with open(os.path.join(out, 'callee.c'), 'w') as f:
        f.writelines(callee)
    with open(os.path.join(out, 'caller.c'), 'w') as f:
        f.writelines(caller)


if __name__ == '__main__':
    main()
