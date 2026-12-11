# Stack usage analyser

`stack_usage.py` computes the worst case stack usage of a call chain in an
ESP8266 firmware build.

The Arduino `loop()` of the ESP8266 runs on a CONT stack of
`CONT_STACKSIZE` (4096 bytes, `cores/esp8266/cont.h` in the ESP8266
core). Any code that the loop calls therefore has to fit into those 4096
bytes, which is easy to violate with a big stack frame in a crypto
routine.

## How it works

1. The frame size of every function is read from the `.su` files that the
   compiler writes with `-fstack-usage`.
2. The call graph is recovered from the object files. The xtensa compiler
   emits `callx0 a0` for every call and loads the target from a literal
   pool, so the callee is named by the `R_XTENSA_ASM_EXPAND` relocation
   that belongs to the `l32r` instruction which loads it.
3. The worst case path is found by a depth first search over that graph,
   adding up the frame sizes along the path.

The result is an upper bound: it adds up the frames of every call on the
path, but it does not model the stack slots that a function may reuse
for different callees.

## Usage

Build the firmware with `-fstack-usage` and point the script at the
build directory:

```sh
pio run -e nodemcuv2
python3 extras/tools/stack_usage.py .pio/build/nodemcuv2 crypto_ed25519_verify
```

```
crypto_ed25519_verify: 3024 bytes
  crypto_ed25519_verify(32) -> wc_ed25519_verify_msg(656) -> ge_double_scalarmult_vartime(1856) -> ge_p3_dbl(144) -> ge_p2_dbl(96) -> fe_sq(240)
```

The script needs the xtensa toolchain of PlatformIO
(`~/.platformio/packages/toolchain-xtensa/bin/xtensa-lx106-elf-*`). The
paths are taken from `~`, override them in the script if they differ.
