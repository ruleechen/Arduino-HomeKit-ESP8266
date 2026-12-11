/* Host-side settings for the ed25519 benchmark.
 *
 * Mirrors src/user_settings.h, but without the Arduino / lwIP dependencies
 * so the curve25519/ed25519 code can be compiled and measured on a
 * workstation.
 *
 * NOTE: keep in sync with src/user_settings.h.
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

static inline void yield(void) { }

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
 * a tracking allocator instead so the peak heap can be observed. */
#define XMALLOC_OVERRIDE
extern void *bench_malloc(size_t n);
extern void *bench_realloc(void *p, size_t n);
extern void  bench_free(void *p);
#define XMALLOC(s, h, t)     bench_malloc((s))
#define XFREE(p, h, t)       bench_free((p))
#define XREALLOC(p, n, h, t) bench_realloc((p), (n))

#define MP_LOW_MEM
#define WOLFCRYPT_ONLY

/* The precomputed tables of ge_operations.c live in flash on the ESP8266. */
#define ICACHE_RODATA_ATTR

/* fe_low_mem.c defines these, but fe_operations.h only declares them when
 * CURVE25519_SMALL / ED25519_SMALL is set. The xtensa build accepts the
 * mismatch as a warning; declare them here so the host build agrees. */
void fe_select(unsigned char *dst, const unsigned char *zero,
        const unsigned char *one, unsigned char condition);
void fprime_select(unsigned char *dst, const unsigned char *zero,
        const unsigned char *one, unsigned char condition);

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
#define HAVE_ED25519
#define WOLFSSL_SHA512

#define MP_16BIT

#endif
