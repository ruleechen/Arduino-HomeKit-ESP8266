# ed25519 verification benchmark

Measures the ed25519 signature verification that the pairing handshake
performs twice: the controller's proof in pair setup (step 2/3) and the
controller's signature in pair verify (step 2/2).

The implementation is selected in `src/user_settings.h`:

| build | implementation | correct? | verify time (host) |
|-------|----------------|----------|--------------------|
| `ESP_GE_DOUBLE_SCALARMULT_VARTIME_LOWMEM` (old default) | `ge_low_mem.c`, a double-and-add ladder | **no** | 5.72 ms |
| `ED25519_SMALL` (`ARDUINO_HOMEKIT_LOWROM`) | `ge_low_mem.c`, complete | yes | 4.64 ms |
| default | `ge_operations.c`, table based | yes | **0.32 ms** |

The times are from a 32 bit build (`NO_CURVED25519_128BIT`), which is
what the ESP8266 uses.

## Why the old default was wrong

`ge_low_mem.c` stores field elements as 32 byte little endian values,
`ge_operations.c` uses the radix 2^25.5 representation. The two cannot be
mixed.

`ESP_GE_DOUBLE_SCALARMULT_VARTIME_LOWMEM` only replaced
`ge_double_scalarmult_vartime()`. `ge_tobytes()`,
`ge_frombytes_negate_vartime()` and `sc_reduce()` still came from
`ge_operations.c`, so the result of the verification was garbage and no
signature ever verified. The bug was invisible because
`crypto_ed25519_verify()` returned `!r && !verified`, which is always
false, i.e. always "verified".

With `ED25519_SMALL` the whole implementation comes from
`ge_low_mem.c`, so the representations match and the result is correct -
that is why `ARDUINO_HOMEKIT_LOWROM` was never affected.

`pairing_test.c` reproduces the three signed messages of the pairing
handshake (pair setup step 3 and pair verify step 2) and checks that a
valid signature is accepted and that a modified message or signature is
rejected:

```
$ ./pairing_test_fast32      # the new default
PASSED (0 failures)

$ ./pairing_test_lowmem32    # the old default
pair setup: controller signs the proof                     ok
valid signature is accepted                                FAILED
...
FAILED (3 failures)
```

## Running it

```sh
./build.sh
./bench_fast32     # the default build
./bench_lowmem32   # the old default
./bench_small      # ARDUINO_HOMEKIT_LOWROM
./pairing_test_fast32
```

## Numbers on the ESP8266

The firmware log shows ~794 ms per verification. With the table based
implementation that becomes ~44 ms, so the two verifications of a pairing
get ~1.5 s faster.

Flash and static RAM do not change much: the 30 KB precomputed table
(`base[32][8]`) is placed in flash by `ICACHE_RODATA_ATTR` and was
already linked in, because `ge_scalarmult_base()` is used to generate the
keys.

## Stack usage

The Arduino `loop()` of the ESP8266 runs on a CONT stack of
`CONT_STACKSIZE` (4096 bytes, `cores/esp8266/cont.h` in the ESP8266
core), so the worst case stack usage of the pairing code has to stay
below that. Measured with the xtensa `-fstack-usage` output and the call
graph recovered from the object files:

| build | ed25519 verify chain | free |
|-------|----------------------|------|
| `ESP_GE_DOUBLE_SCALARMULT_VARTIME_LOWMEM` (old default) | 1728 B | 2368 B |
| default, before the slide buffer change | 3536 B | 560 B |
| default, after the slide buffer change | **3024 B** | **1072 B** |
| `ARDUINO_HOMEKIT_LOWROM` | 1664 B | 2432 B |

To get there, `ge_double_scalarmult_vartime()` in `ge_operations.c` was
changed to keep the two slide windows in `.bss` instead of on the stack:

```c
static signed char ge_aslide[256];
static signed char ge_bslide[256];
```

They are only used to look up the precomputed points, so they do not
have to survive the main loop. This saves 512 bytes of stack and, as a
side effect, makes the verification faster on the host (0.32 ms ->
0.12 ms), because the arrays no longer have to be spilled to memory
around every call.

`ed25519` verification is not reentrant, so a single shared buffer is
enough.
