/* Host-side mirror of src/user_settings.h for the wolfSSL bignum benchmark.
 *
 * It reproduces every knob that affects src/wolfcrypt/src/integer.c, but
 * drops the Arduino / lwIP dependencies so the code can be compiled and
 * measured on a workstation.
 *
 * NOTE: keep the tuning block in sync with src/user_settings.h.
 */
#ifndef wolfcrypt_user_settings_h
#define wolfcrypt_user_settings_h

#define WOLFSSL_USER_SETTINGS

#include "stdint.h"
#include "stddef.h"
#include "stdlib.h"
#include "stdio.h"

/* homekit_debug.h equivalents (no-op on the host) */
#define INFO(message, ...)  do {} while (0)
#define DEBUG(message, ...) do {} while (0)
#define ERROR(message, ...) do {} while (0)

/* Arduino yield() used by s_mp_exptmod() / mp_exptmod_fast() */
static inline void yield(void) { }

/* host RNG source (mirrors CUSTOM_RAND_GENERATE_BLOCK in the firmware) */
static inline int hwrand_generate_block(uint8_t *buf, size_t len) {
    size_t i;
    static uint32_t s = 0x9e3779b9u;
    for (i = 0; i < len; i++) {
        s ^= s << 13; s ^= s >> 17; s ^= s << 5;
        buf[i] = (uint8_t)(s >> 24);
    }
    return 0;
}
#define CUSTOM_RAND_GENERATE_BLOCK hwrand_generate_block

#define WC_NO_HARDEN
#define NO_WOLFSSL_DIR
#define SINGLE_THREADED
#define NO_INLINE

/* The firmware uses NO_WOLFSSL_MEMORY (plain malloc). The benchmark swaps in
 * a tracking allocator instead so the peak heap can be observed; the
 * allocation sizes are identical, so the figures transfer to the ESP8266. */
#define XMALLOC_OVERRIDE
extern void *bench_malloc(size_t n);
extern void *bench_realloc(void *p, size_t n);
extern void  bench_free(void *p);
#define XMALLOC(s, h, t)     bench_malloc((s))
#define XFREE(p, h, t)       bench_free((p))
#define XREALLOC(p, n, h, t) bench_realloc((p), (n))

#define MP_LOW_MEM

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

#define WOLFSSL_SHA512

/* --- tuning knobs under test (overridden from the command line) --- */
#ifndef ESP_INTEGER_WINSIZE
#define ESP_INTEGER_WINSIZE 2
#endif

#ifdef BENCH_FORCE_S_MP_EXPTMOD
#define ESP_FORCE_S_MP_EXPTMOD
#endif

#define MP_16BIT

#endif
