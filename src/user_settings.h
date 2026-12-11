#ifndef wolfcrypt_user_settings_h
#define wolfcrypt_user_settings_h

#define WOLFSSL_USER_SETTINGS

//#define ARDUINO_HOMEKIT_LOWROM

//skip ed25519_verify, see crypto_ed25519_verify in crypto.c
//Pair Verify Step 2/2: skip=35ms, not-skip=794ms
//#define ARDUINO_HOMEKIT_SKIP_ED25519_VERIFY

#include "stdint.h"
#include "stddef.h"
#include "stdlib.h"
#include "osapi.h"
#include "homekit_debug.h"

static inline int hwrand_generate_block(uint8_t *buf, size_t len) {
	os_get_random(buf, len);
    return 0;
}

#define WC_NO_HARDEN
#define NO_WOLFSSL_DIR
#define SINGLE_THREADED
#define WOLFSSL_LWIP
#define NO_INLINE

#define NO_WOLFSSL_MEMORY
#define MP_LOW_MEM

#define CUSTOM_RAND_GENERATE_BLOCK hwrand_generate_block

//==========
// added
//==========
#define WOLFCRYPT_ONLY

#define NO_ASN
#define NO_AES
#define NO_RC4
#define NO_RSA
#define NO_SHA256
#define NO_DH
#define NO_DSA
#define NO_CODING
#define NO_SHA
#define NO_MD5

#define HAVE_CURVE25519
#define HAVE_CHACHA
#define HAVE_POLY1305
#define HAVE_ED25519
#define WOLFSSL_SHA512
#define WOLFCRYPT_HAVE_SRP
#define HAVE_HKDF

#define WC_NO_HASHDRBG

#define WOLFSSL_BASE64_ENCODE

//see integer.c
//The SRP handshake performs four 3072-bit modular exponentiations
//(RFC5054 group, N_SIZE = 384). Measured on the host with extras/bench
//(min of 7 runs, 4 modexps, peak heap):
//
//   reduction   window   time       peak heap
//   Barrett     2        146.5 ms   6.2 KB    <- default (lowest memory)
//   Barrett     3        142.2 ms   8.2 KB
//   Barrett     4        140.8 ms  12.4 KB
//   Montgomery  3        140.2 ms   8.5 KB
//   Montgomery  4        136.7 ms  12.1 KB    <- fastest
//   Montgomery  5        138.3 ms  20.3 KB
//
// The Montgomery path is ~8% faster (~1.8s on an ESP8266) but needs ~6KB
// more heap at peak, so it stays opt-in: uncomment ARDUINO_HOMEKIT_SRP_FAST
// below if the device has enough free heap. The reduction algorithm does
// not change the result, only the speed and the memory usage.
//
// winsize must never exceed log2(TAB_SIZE); TAB_SIZE is 32 with
// MP_LOW_MEM, so 5 is the hard maximum (integer.c clamps it anyway).
#ifdef ARDUINO_HOMEKIT_SRP_FAST
// Montgomery reduction, 4-bit window
#undef ESP_FORCE_S_MP_EXPTMOD
#define ESP_INTEGER_WINSIZE 4
#else
// Barrett reduction, 2-bit window: the lowest memory footprint
#define ESP_INTEGER_WINSIZE 2
#define ESP_FORCE_S_MP_EXPTMOD
#endif


#define MP_16BIT //faster than 32bit in ESP8266

#if defined(ARDUINO_HOMEKIT_LOWROM)

#define CURVE25519_SMALL
#define ED25519_SMALL  //关联ED25519，关闭这个之后编译dram会超（stack mem太大）
//`.bss' is not within region `dram0_0_seg'

#endif
// The default configuration uses the complete implementation in
// ge_operations.c. It is correct and ~18x faster than the double-and-add
// ladder in ge_low_mem.c (measured, see extras/bench/ed25519).
//
// Do not define ESP_GE_DOUBLE_SCALARMULT_VARTIME_LOWMEM here: that macro
// only replaces ge_double_scalarmult_vartime(), while ge_tobytes(),
// ge_frombytes_negate_vartime() and sc_reduce() still come from
// ge_operations.c. The two use different field element representations
// (32 byte little endian vs. radix 2^25.5), so the result is garbage and
// no signature ever verifies. Use ED25519_SMALL (see
// ARDUINO_HOMEKIT_LOWROM above) for a consistent low memory build.

#endif
