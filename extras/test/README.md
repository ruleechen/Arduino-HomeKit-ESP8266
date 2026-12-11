# HAP frame decryption regression test

A host test for the path that every **encrypted** request goes through:
`homekit_client_process()` -> `client_decrypt_()` in
`src/arduino_homekit_server.cpp`.

## Running it

```sh
./build.sh
./decrypt_test
```

The test extracts `client_decrypt_()` and `homekit_client_process()` from
the real source file - the working tree and a pinned baseline revision -
so it always exercises the code that ships instead of a copy of it.

The cipher is replaced by a reversible XOR "encryption", which lets the
test compare the reassembled plaintext byte for byte. The same three
HAP frames (40, 1024 and 7 bytes of payload) are pushed through a fake
socket with ten different fragmentations, so every way the TCP stream
can be split is covered.

Each implementation runs in its own process because the old one can
crash.

## Result

```
socket chunk=1      old: CRASH    new: PASS
socket chunk=2      old: CRASH    new: PASS
socket chunk=17     old: CRASH    new: PASS
socket chunk=18     old: CRASH    new: PASS
socket chunk=100    old: FAIL     new: PASS
socket chunk=1042   old: FAIL     new: PASS
socket chunk=1060   old: FAIL     new: PASS
socket chunk=1080   old: FAIL     new: PASS
socket chunk=1125   old: FAIL     new: PASS
socket chunk=1125   old: FAIL     new: PASS

old: 0 pass / 10 fail
new: 10 pass / 0 fail
```

The four crashes are the `size_t` underflow in the plaintext size
estimate: a partial frame of fewer than 18 bytes makes the estimate
wrap to ~2^64, the `malloc` fails and the decrypt writes through a NULL
pointer. The remaining failures are wrong plaintext - uninitialized heap
fed to the HTTP parser, chunks overwriting each other, and the tail of an
incomplete frame being dropped instead of being kept.

## Comparing against another revision

```sh
BASELINE=<sha> ./build.sh
```

The default baseline is `5562dc4`, the revision right before
`fix(server): rewrite the HAP frame decryption path`.
