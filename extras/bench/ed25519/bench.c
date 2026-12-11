/* Benchmark of the ed25519 verification path used by the pair verify
 * handshake.
 *
 * src/arduino_homekit_server.cpp verifies two ed25519 signatures during a
 * pairing: the client's proof in pair setup (step 2/3) and the client's
 * signature in pair verify (step 2/2). On an ESP8266 each of them takes
 * ~794 ms.
 *
 * src/user_settings.h selects which implementation is used:
 *
 *   ESP_GE_DOUBLE_SCALARMULT_VARTIME_LOWMEM   ge_low_mem.c, a plain
 *                                               double-and-add ladder
 *   (not defined)                             ge_operations.c, a
 *                                               table based implementation
 *
 * This measures the time and the peak heap of both.
 *
 * See README.md for the recorded results.
 */
#include <wolfssl/wolfcrypt/settings.h>
#include <wolfssl/wolfcrypt/ed25519.h>
#include <wolfssl/wolfcrypt/random.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ---------------- tracking allocator ---------------- */
static size_t g_cur = 0, g_peak = 0;
static int g_track = 0;

#define HDR 16   /* keep 16-byte alignment */
static void track_add(size_t n) {
    g_cur += n;
    if (g_cur > g_peak) g_peak = n > g_peak ? g_cur : g_peak;
}
static void track_sub(size_t n) { if (g_cur >= n) g_cur -= n; else g_cur = 0; }

void *bench_malloc(size_t n) {
    unsigned char *raw = (unsigned char *)malloc(n + HDR);
    size_t *sz;
    if (!raw) return NULL;
    sz = (size_t *)raw; *sz = n;
    if (g_track) track_add(n);
    return raw + HDR;
}
void *bench_realloc(void *p, size_t n) {
    unsigned char *raw;
    size_t old;
    if (!p) return bench_malloc(n);
    raw = (unsigned char *)p - HDR;
    old = *(size_t *)raw;
    raw = (unsigned char *)realloc(raw, n + HDR);
    if (!raw) return NULL;
    *(size_t *)raw = n;
    if (g_track) { track_sub(old); track_add(n); }
    return raw + HDR;
}
void bench_free(void *p) {
    unsigned char *raw;
    size_t old;
    if (!p) return;
    raw = (unsigned char *)p - HDR;
    old = *(size_t *)raw;
    if (g_track) track_sub(old);
    free(raw);
}
static void track_reset(void) { g_cur = 0; g_peak = 0; g_track = 1; }

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1.0e6;
}

#define REPS 7

int main(void) {
    ed25519_key key;
    WC_RNG rng;
    byte pk[ED25519_PUB_KEY_SIZE];
    word32 pk_len = sizeof(pk);
    byte sig[ED25519_SIG_SIZE];
    word32 sig_len = sizeof(sig);
    byte msg[64];
    int verify = 0;
    double best = 1e30;
    size_t peak = 0;
    int i;

    printf("implementation : ");
#ifdef ESP_GE_DOUBLE_SCALARMULT_VARTIME_LOWMEM
    printf("ge_double_scalarmult_vartime_lowmem (ge_low_mem.c)\n");
#else
    printf("ge_double_scalarmult_vartime (ge_operations.c, table based)\n");
#endif
#ifdef NO_CURVED25519_128BIT
    printf("field element  : int32_t fe[10]   (same as the ESP8266)\n");
#else
    printf("field element  : int64_t fe[5]    (64 bit host)\n");
#endif
#ifdef ED25519_SMALL
    printf("build          : ED25519_SMALL (self consistent low memory build)\n");
#endif

    if (wc_ed25519_init(&key) != 0) {
        printf("wc_ed25519_init failed\n");
        return 1;
    }
    for (i = 0; i < (int) sizeof(msg); i++)
        msg[i] = (byte)(i * 7 + 1);

    /* The firmware does the same (src/crypto.c, crypto_ed25519_generate). */
    if (wc_ed25519_make_key(&rng, ED25519_KEY_SIZE, &key) != 0) {
        printf("wc_ed25519_make_key failed\n");
        return 1;
    }
    if (wc_ed25519_export_public(&key, pk, &pk_len) != 0) {
        printf("wc_ed25519_export_public failed\n");
        return 1;
    }
    if (wc_ed25519_sign_msg(msg, sizeof(msg), sig, &sig_len, &key) != 0) {
        printf("wc_ed25519_sign_msg failed\n");
        return 1;
    }

    for (i = 0; i < REPS; i++) {
        double t0, t1;
        track_reset();
        t0 = now_ms();
        wc_ed25519_verify_msg(sig, sig_len, msg, sizeof(msg), &verify, &key);
        t1 = now_ms();
        if (g_peak > peak) peak = g_peak;
        if (t1 - t0 < best) best = t1 - t0;
    }
    g_track = 0;

    printf("signature valid : %s\n", verify ? "yes" : "NO");
    printf("verify time     : %10.3f ms  (min of %d)\n", best, REPS);
    printf("peak heap       : %10zu bytes\n", peak);

    wc_ed25519_free(&key);
    return verify ? 0 : 1;
}
