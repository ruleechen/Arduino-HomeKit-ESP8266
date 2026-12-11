# Benchmarks

Two benchmarks that measure the code of this library on the host:

* this file: the wolfSSL big-integer code that `src/crypto.c` uses for
  SRP-6a.
* [`ed25519/README.md`](ed25519/README.md): the ed25519 signing and
  verification that the pairing handshake uses.

## SRP / bignum benchmark

Measures the wolfSSL big-integer code that this library ships in
`src/wolfcrypt/src/integer.c`, using the 3072-bit RFC5054 group that
`src/crypto.c` uses for SRP-6a (`N_SIZE = 384`).

It answers two questions that are hard to settle by reading the code:

1. **How much of the pairing time is really spent where?** The SRP server
   side performs four modular exponentiations per pairing
   (`wc_SrpGetVerifier`, `wc_SrpGetPublic`, and two inside
   `wc_SrpComputeKey`) plus three `mulmod`/`mod` calls.
2. **Which `src/user_settings.h` configuration is worth using?** The
   reduction algorithm (Barrett vs. Montgomery) and the window size
   (`ESP_INTEGER_WINSIZE`) trade time against peak heap, and the ESP8266
   heap is the binding constraint.

## Running it

```sh
./build.sh
./bench_baseline     # the configuration the firmware ships with
./bench_fast4        # Montgomery + 4-bit window
```

Requires a C compiler, `python3` and `clock_gettime` (macOS / Linux).

## Recorded results

Host: macOS, `-O2`. Times are the minimum of 7 runs.

| reduction | window | 4 modexps | peak heap |
|-----------|--------|-----------|-----------|
| Barrett (`ESP_FORCE_S_MP_EXPTMOD`) | 2 | 146.5 ms | 6.2 KB |
| Barrett | 3 | 142.2 ms | 8.2 KB |
| Barrett | 4 | 140.8 ms | 12.4 KB |
| Barrett | 5 | 138.9 ms | 20.6 KB |
| Montgomery | 2 | 147.0 ms | 7.4 KB |
| Montgomery | 3 | 140.2 ms | 8.5 KB |
| **Montgomery** | **4** | **136.7 ms** | **12.1 KB** |
| Montgomery | 5 | 138.3 ms | 20.3 KB |

Scaling to an ESP8266 @160MHz (the firmware measures ~157x slower than the
host for this workload), Montgomery with a 4-bit window saves roughly
**1.8 s** of the ~23 s of SRP arithmetic.

### What the numbers say

* The three `mulmod`/`mod` calls in `srp.c` (lines 530, 532 and 671) cost
  **~0.6 %** of the total — replacing their long division with Barrett
  reduction is not worth the complexity.
* The cost is dominated by the **squarings and reductions**, which do not
  shrink when the window grows. That is why `winsize` 3, 4 and 5 all land
  within a few percent of each other, and why the original comment in
  `src/user_settings.h` ("winsize of {2,3,4,5} are same performance") was
  right for the Barrett path.
* Above a window of 5 there is nothing to gain: `MP_LOW_MEM` caps the
  internal table at `TAB_SIZE == 32` entries, and `1 << 5 == 32` is exactly
  the limit. A window of 6 used to write past the end of that table.

## Caveat

The host is much faster per multiply than an ESP8266, so absolute times do
not transfer — only the ratios between configurations do. The heap figures
do transfer directly: they are the sizes of the same allocations.
