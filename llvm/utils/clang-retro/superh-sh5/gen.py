#!/usr/bin/env python3
"""Make an ABI test for the SH-5 calling convention.

The script writes abi.h, caller.c and callee.c to the folder that the first
argument names. The second argument is the seed. The third argument is the
set of types: "all" (the default, for SHcompact) or "int" (for SHmedia
code generation, which does not do floating point, structures of more than
8 bytes and variable arguments yet). callee.c has functions with many argument lists: integers,
small integers, 64-bit integers, pointers, floats, doubles and structures
of 1 to 40 bytes, up to 16 arguments, and some functions with variable
arguments. Each function returns a value that it makes from a checksum of
its arguments. caller.c calls each function with known values and prints
the results. When GCC and clang build the two files in each mix, the output
must be the same.
"""

import os
import random
import sys

# The structures: name -> (C members, the initializer for a seed).
STRUCTS = {
    's1': ('char a;', lambda r: '{%d}' % r.randint(-128, 127)),
    's3': ('char a[3];', lambda r: '{{%d, %d, %d}}' % tuple(
        r.randint(-128, 127) for _ in range(3))),
    's4': ('short a, b;', lambda r: '{%d, %d}' % (
        r.randint(-32768, 32767), r.randint(-32768, 32767))),
    's6': ('char a[6];', lambda r: '{{%s}}' % ', '.join(
        str(r.randint(-128, 127)) for _ in range(6))),
    's8': ('int a, b;', lambda r: '{%d, %d}' % (
        r.randint(-99999, 99999), r.randint(-99999, 99999))),
    's9': ('char a[9];', lambda r: '{{%s}}' % ', '.join(
        str(r.randint(-128, 127)) for _ in range(9))),
    's12': ('int a, b, c;', lambda r: '{%d, %d, %d}' % tuple(
        r.randint(-99999, 99999) for _ in range(3))),
    's20': ('int a[5];', lambda r: '{{%s}}' % ', '.join(
        str(r.randint(-99999, 99999)) for _ in range(5))),
    's40': ('int a[10];', lambda r: '{{%s}}' % ', '.join(
        str(r.randint(-99999, 99999)) for _ in range(10))),
    'sf': ('float f;', lambda r: '{%d.25f}' % r.randint(-500, 500)),
    'sd': ('double d;', lambda r: '{%d.125}' % r.randint(-9000, 9000)),
}

# The C type, the conversion of a value to unsigned, and a function that
# makes a literal for a seed.
TYPES = {
    'int': ('(unsigned)({v})', lambda r: str(r.randint(-100000, 100000))),
    'char': ('(unsigned)({v})', lambda r: str(r.randint(-128, 127))),
    'short': ('(unsigned)({v})', lambda r: str(r.randint(-32768, 32767))),
    'unsigned char': ('(unsigned)({v})', lambda r: str(r.randint(0, 255))),
    'long long': ('hll({v})',
                  lambda r: '%dLL' % r.randint(-(1 << 62), 1 << 62)),
    'float': ('(unsigned)(int)(({v}) * 16.0f)',
              lambda r: '%d.%02df' % (r.randint(-500, 500), r.randint(0, 99))),
    'double': ('(unsigned)(int)(({v}) * 64.0)',
               lambda r: '%d.%03d' % (r.randint(-9000, 9000), r.randint(0, 999))),
    'int *': ('(unsigned)(*({v}))', None),
}
for _name, (_members, _init) in STRUCTS.items():
    TYPES['struct ' + _name] = (
        'h_%s({v})' % _name,
        lambda r, n=_name, i=_init: '(struct %s)%s' % (n, i(r)))

# How a function makes its result of each type from the checksum h.
RET_MAKE = {
    'int': '(int)h', 'char': '(char)h', 'short': '(short)h',
    'unsigned char': '(unsigned char)h', 'float': '(float)(int)(h & 0xffff)',
    'double': '(double)(int)h', 'long long': '((long long)h << 29) ^ h',
}
for _name in STRUCTS:
    RET_MAKE['struct ' + _name] = 'mk_%s(h)' % _name
RET_TYPES = list(RET_MAKE)

# The types that a variable argument can have (no promoted types).
VA_TYPES = ['int', 'long long', 'double', 'int *', 'struct s3', 'struct s6',
            'struct s8', 'struct s12', 'struct s20', 'struct sd']


def header():
    """Return abi.h without the prototypes: the structures, their checksum
    functions and their make functions."""
    out = ['#include <stdarg.h>\n',
           'static inline unsigned hll(long long v) {\n'
           '  return (unsigned)v ^ (unsigned)(v >> 32) * 5u;\n}\n']
    for name, (members, _) in STRUCTS.items():
        out.append('struct %s { %s };\n' % (name, members))
        # The checksum: each byte (or the float member) times its place.
        if name in ('sf', 'sd'):
            out.append('static inline unsigned h_%s(struct %s v) {\n'
                       '  return (unsigned)(int)(v.%s * 8);\n}\n'
                       % (name, name, name[1]))
            out.append('static inline struct %s mk_%s(unsigned h) {\n'
                       '  struct %s v = {(int)(h & 0xfff)};\n  return v;\n}\n'
                       % (name, name, name))
            continue
        out.append('static inline unsigned h_%s(struct %s v) {\n'
                   '  const signed char *p = (const signed char *)&v;\n'
                   '  unsigned h = 0, i;\n'
                   '  for (i = 0; i < sizeof v; i++)\n'
                   '    h = h * 33u + (unsigned)p[i];\n'
                   '  return h;\n}\n' % (name, name))
        out.append('static inline struct %s mk_%s(unsigned h) {\n'
                   '  struct %s v;\n  signed char *p = (signed char *)&v;\n'
                   '  unsigned i;\n'
                   '  for (i = 0; i < sizeof v; i++, h = h * 7u + 1u)\n'
                   '    p[i] = (signed char)(h >> 3);\n'
                   '  return v;\n}\n' % (name, name, name))
    return out


# The types of the "int" set: no floating point and no structure of more
# than 8 bytes.
INT_STRUCTS = ['s1', 's3', 's4', 's6', 's8']


def is_int_type(t):
    """Return True if the type t is in the "int" set."""
    if t in ('float', 'double'):
        return False
    return not t.startswith('struct ') or t[7:] in INT_STRUCTS


def make_functions(rng, count, int_only):
    """Return a list of (return type, named argument types, variable
    argument types or None) triples. With int_only, use the "int" set and
    no variable arguments."""
    names = list(TYPES)
    weights = [4, 1, 1, 1, 2, 3, 3, 1] + [1] * len(STRUCTS)
    ret_types = RET_TYPES
    if int_only:
        weights = [w for t, w in zip(names, weights) if is_int_type(t)]
        names = [t for t in names if is_int_type(t)]
        ret_types = [t for t in RET_TYPES if is_int_type(t)]
    funcs = []
    for _ in range(count):
        if not int_only and rng.random() < 0.2:
            # The last named argument of va_start must not be a promoted
            # type.
            named = rng.choices(names, weights, k=rng.randint(0, 3))
            named.append(rng.choice(VA_TYPES))
            var = rng.choices(VA_TYPES, k=rng.randint(0, 10))
        else:
            named = rng.choices(names, weights, k=rng.randint(0, 16))
            var = None
        funcs.append((rng.choice(ret_types), named, var))
    return funcs


def main():
    out = sys.argv[1]
    rng = random.Random(int(sys.argv[2]) if len(sys.argv) > 2 else 1)
    int_only = len(sys.argv) > 3 and sys.argv[3] == 'int'
    funcs = make_functions(rng, 120, int_only)
    proto = header()
    callee = ['#include "abi.h"\n']
    caller = ['#include "abi.h"\n', 'void puthex(unsigned);\n',
              'int g[4] = {11, 22, 33, 44};\n', 'int main(void) {\n',
              '  unsigned s = 0;\n']
    for i, (ret, named, var) in enumerate(funcs):
        params = ', '.join('%s a%d' % (t, k) for k, t in enumerate(named))
        if var is not None:
            params += ', ...'
        proto.append('%s f%d(%s);\n' % (ret, i, params or 'void'))
        args = named + (var or [])
        # The checksum: each argument times a different odd number.
        terms = ['%s * %du' % (TYPES[t][0].format(v='a%d' % k), 2 * k + 3)
                 for k, t in enumerate(args)]
        body = ' + '.join(terms) if terms else '7u'
        fetch = ''
        if var is not None:
            fetch = '  va_list ap;\n  va_start(ap, a%d);\n' % (len(named) - 1)
            for k, t in enumerate(var):
                fetch += '  %s a%d = va_arg(ap, %s);\n' % (
                    t, len(named) + k, t)
            fetch += '  va_end(ap);\n'
        callee.append('%s f%d(%s) {\n%s  unsigned h = %s;\n  h ^= h >> 7;\n'
                      '  return %s;\n}\n'
                      % (ret, i, params or 'void', fetch, body, RET_MAKE[ret]))
        vals = []
        for k, t in enumerate(args):
            vals.append('&g[%d]' % (k % 4) if t == 'int *' else TYPES[t][1](rng))
        call = 'f%d(%s)' % (i, ', '.join(vals))
        conv = TYPES[ret][0].format(v=call)
        caller.append('  { unsigned r = %s;\n    puthex(r);\n'
                      '    s = s * 31 + r; }\n' % conv)
    caller.append('  puthex(s);\n  return 0;\n}\n')
    with open(os.path.join(out, 'abi.h'), 'w') as f:
        f.writelines(proto)
    with open(os.path.join(out, 'callee.c'), 'w') as f:
        f.writelines(callee)
    with open(os.path.join(out, 'caller.c'), 'w') as f:
        f.writelines(caller)


if __name__ == '__main__':
    main()
