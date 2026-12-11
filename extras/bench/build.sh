#!/bin/sh
# Build the host benchmark in several configurations.
#
#   barrettN : ESP_FORCE_S_MP_EXPTMOD + window N   (the low-memory path)
#   fastN    : Montgomery path + window N
#
# Usage: ./build.sh && ./bench_baseline
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "$HERE/../.." && pwd)

CFLAGS="-O2 -I$HERE -I$REPO/src -I$REPO/src/wolfssl -Wall -Wno-unused-function -Wno-unused-variable"

# Extract the 3072-bit RFC5054 group straight from src/crypto.c so the
# benchmark always uses the exact same modulus as the firmware.
python3 - "$REPO/src/crypto.c" "$HERE/n_group.h" <<'PY'
import re, sys
src = open(sys.argv[1]).read()
m = re.search(r'const byte PROGMEM N\[\] = \{(.*?)\};', src, re.S)
vals = [v.strip() for v in m.group(1).split(',') if v.strip()]
out = ['/* auto-generated from src/crypto.c -- do not edit */',
       '#ifndef N_GROUP_H', '#define N_GROUP_H', '',
       '#include <stdint.h>', '',
       '#define N_SIZE %d' % len(vals), '',
       'static const uint8_t N_GROUP[N_SIZE] = {']
out += ['    ' + ', '.join(vals[i:i+12]) + ',' for i in range(0, len(vals), 12)]
out += ['};', '', '#endif', '']
open(sys.argv[2], 'w').write('\n'.join(out))
print('n_group.h: %d bytes' % len(vals))
PY

build() {
  name=$1; shift
  gcc $CFLAGS "$@" \
      "$HERE/bench.c" \
      "$REPO/src/wolfcrypt/src/integer.c" \
      "$REPO/src/wolfcrypt/src/misc.c" \
      -o "$HERE/bench_$name"
}

build baseline -DBENCH_FORCE_S_MP_EXPTMOD -DESP_INTEGER_WINSIZE=2
build barrett3 -DBENCH_FORCE_S_MP_EXPTMOD -DESP_INTEGER_WINSIZE=3
build barrett4 -DBENCH_FORCE_S_MP_EXPTMOD -DESP_INTEGER_WINSIZE=4
build barrett5 -DBENCH_FORCE_S_MP_EXPTMOD -DESP_INTEGER_WINSIZE=5
build fast2    -DESP_INTEGER_WINSIZE=2
build fast3    -DESP_INTEGER_WINSIZE=3
build fast4    -DESP_INTEGER_WINSIZE=4
build fast5    -DESP_INTEGER_WINSIZE=5

echo "built: baseline barrett3 barrett4 barrett5 fast2 fast3 fast4 fast5"
