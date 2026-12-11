#!/bin/sh
# Build the ed25519 benchmark and the pairing test in all configurations.
#
#   lowmem : ESP_GE_DOUBLE_SCALARMULT_VARTIME_LOWMEM (the old default: the
#            double-and-add ladder from ge_low_mem.c)
#   fast   : the table based ge_double_scalarmult_vartime from
#            ge_operations.c (the new default)
#   small  : ED25519_SMALL, the self consistent low memory build that
#            ARDUINO_HOMEKIT_LOWROM uses
#
# The "32" variants use NO_CURVED25519_128BIT, which makes them use the
# int32_t fe[10] field element representation of the ESP8266.
#
# Usage: ./build.sh && ./bench_fast32 && ./pairing_test32
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "$HERE/../../.." && pwd)

CFLAGS="-O2 -I$HERE -I$REPO/src -I$REPO/src/wolfssl -Wall -Wno-unused-function -Wno-unused-variable"
# fe_low_mem.c calls fe_select()/fprime_select() before they are declared
# when only ESP_GE_DOUBLE_SCALARMULT_VARTIME_LOWMEM is set. The xtensa
# build accepts that as a warning, so accept it here too.
CFLAGS="$CFLAGS -Wno-implicit-function-declaration -Wno-int-conversion -Wno-incompatible-pointer-types"

WOLFSSL="$REPO/src/wolfcrypt/src/ed25519.c \
         $REPO/src/wolfcrypt/src/ge_operations.c \
         $REPO/src/wolfcrypt/src/ge_low_mem.c \
         $REPO/src/wolfcrypt/src/fe_operations.c \
         $REPO/src/wolfcrypt/src/fe_low_mem.c \
         $REPO/src/wolfcrypt/src/sha512.c \
         $REPO/src/wolfcrypt/src/hash.c \
         $REPO/src/wolfcrypt/src/random.c \
         $REPO/src/wolfcrypt/src/misc.c"

# build <name> <program> <extra flags...>
build() {
    name=$1
    prog=$2
    shift 2
    gcc $CFLAGS "$@" "$HERE/$prog" $WOLFSSL -o "$HERE/$name"
}

build bench_lowmem     bench.c      -DESP_GE_DOUBLE_SCALARMULT_VARTIME_LOWMEM
build bench_fast       bench.c
build bench_lowmem32   bench.c      -DNO_CURVED25519_128BIT -DESP_GE_DOUBLE_SCALARMULT_VARTIME_LOWMEM
build bench_fast32     bench.c      -DNO_CURVED25519_128BIT
build bench_small      bench.c      -DNO_CURVED25519_128BIT -DED25519_SMALL -DCURVE25519_SMALL

build pairing_test_lowmem pairing_test.c -DESP_GE_DOUBLE_SCALARMULT_VARTIME_LOWMEM
build pairing_test_fast   pairing_test.c
build pairing_test_lowmem32 pairing_test.c -DNO_CURVED25519_128BIT -DESP_GE_DOUBLE_SCALARMULT_VARTIME_LOWMEM
build pairing_test_fast32   pairing_test.c -DNO_CURVED25519_128BIT
build pairing_test_small    pairing_test.c -DNO_CURVED25519_128BIT -DED25519_SMALL -DCURVE25519_SMALL

echo "built: bench_{lowmem,fast,lowmem32,fast32,small} pairing_test_{lowmem,fast,lowmem32,fast32,small}"
