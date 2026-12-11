/* Benchmark of the exact wolfSSL bignum code shipped in src/wolfcrypt/src.
 *
 * Models the SRP-6a server-side work performed by src/wolfcrypt/src/srp.c
 * with the 3072-bit RFC5054 group used by src/crypto.c (N_SIZE = 384).
 *
 * For every configuration it reports
 *   - the wall time of each SRP operation (minimum of REPS runs), and
 *   - the peak heap in bytes (the ESP8266 constraint that limits the
 *     window size).
 *
 * See README.md for how to run it and for the recorded results.
 */
#include <wolfssl/wolfcrypt/settings.h>
#include <wolfssl/wolfcrypt/integer.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "n_group.h"

/* ---------------- tracking allocator ---------------- */
static size_t g_cur = 0, g_peak = 0;
static int g_track = 0;

#define HDR 16   /* keep 16-byte alignment */
static void track_add(size_t n) {
    g_cur += n;
    if (g_cur > g_peak) g_peak = g_cur;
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

/* ---------------- helpers ---------------- */
static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1.0e6;
}

static uint32_t rs = 0x12345678u;
static uint8_t next_byte(void) {
    rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5;
    return (uint8_t)(rs >> 24);
}
static void fill_rand(mp_int *a, int nbytes) {
    uint8_t buf[512];
    int i;
    for (i = 0; i < nbytes; i++) buf[i] = next_byte();
    buf[0] &= 0x7f;
    mp_read_unsigned_bin(a, buf, nbytes);
}

#define REPS 7

typedef struct {
    const char *name;
    double ms;          /* min of REPS */
    size_t peak_bytes;  /* peak heap during this op */
} result_t;

static void run_op(result_t *r, void (*fn)(void)) {
    double best = 1e30;
    size_t peak = 0;
    int i;
    for (i = 0; i < REPS; i++) {
        double t0, t1;
        track_reset();
        t0 = now_ms();
        fn();
        t1 = now_ms();
        if (g_peak > peak) peak = g_peak;
        if (t1 - t0 < best) best = t1 - t0;
    }
    g_track = 0;
    r->ms = best;
    r->peak_bytes = peak;
}

/* ---- operation wrappers (mirror src/wolfcrypt/src/srp.c) ---- */
static mp_int o_g, o_x, o_b, o_u, o_A, o_v, o_vu, o_N, o_out;

static void op_get_verifier(void) { mp_exptmod(&o_g, &o_x, &o_N, &o_out); }
static void op_get_public(void)   { mp_exptmod(&o_g, &o_b, &o_N, &o_out); }
static void op_vu(void)           { mp_exptmod(&o_v, &o_u, &o_N, &o_out); }
static void op_final(void)        { mp_exptmod(&o_A, &o_b, &o_N, &o_out); }
static void op_mulmod_target(void){ mp_mulmod(&o_A, &o_vu, &o_N, &o_out); }
static void op_mulmod_kv(void)    { mp_mulmod(&o_x, &o_v, &o_N, &o_out); }
static void op_mod(void)          { mp_mod(&o_A, &o_N, &o_out); }

int main(void) {
    mp_int x, b, u, A, v, vu, prod;
    result_t r_ver, r_pub, r_vu, r_mul, r_mulkv, r_mod, r_fin;
    double total_exptmod, p03, pairing;
    size_t peak_all;

    mp_init_multi(&o_N, &o_g, &o_x, &o_b, &o_u, &o_A);
    mp_init_multi(&o_v, &o_vu, &o_out, NULL, NULL, NULL);
    mp_init_multi(&x, &b, &u, &A, &v, &vu);
    mp_init(&prod);

    mp_read_unsigned_bin(&o_N, N_GROUP, N_SIZE);
    mp_read_unsigned_bin(&o_g, (const byte*)"\x05", 1);
    fill_rand(&x, 64);    mp_copy(&x, &o_x);      /* x = H(salt|H(user:pass)), 512-bit */
    fill_rand(&b, 32);    mp_copy(&b, &o_b);      /* b = SRP private key,         256-bit */
    fill_rand(&u, 64);    mp_copy(&u, &o_u);      /* u = H(A|B),                 512-bit */
    fill_rand(&A, N_SIZE); mp_mod(&A, &o_N, &A);  /* A = client public key            */
    mp_copy(&A, &o_A);

    printf("N digits = %d, DIGIT_BIT = %d, MP_WARRAY = %d\n",
           o_N.used, DIGIT_BIT, MP_WARRAY);
#ifdef ESP_FORCE_S_MP_EXPTMOD
    printf("mp_exptmod path : s_mp_exptmod (Barrett)   [ESP_FORCE_S_MP_EXPTMOD]\n");
#else
    printf("mp_exptmod path : mp_exptmod_fast (Montgomery)\n");
#endif
    printf("winsize         : %d\n", ESP_INTEGER_WINSIZE);

    /* prime the caches so the first timed op isn't penalised */
    mp_exptmod(&o_g, &o_x, &o_N, &o_v);
    mp_copy(&o_v, &v);
    mp_exptmod(&o_v, &o_u, &o_N, &o_vu);
    mp_copy(&o_vu, &vu);
    mp_mulmod(&o_A, &o_vu, &o_N, &prod);
    mp_copy(&prod, &o_A);   /* o_A now holds A*v^u mod N, ready for the final exptmod */

    run_op(&r_ver, op_get_verifier);
    run_op(&r_pub, op_get_public);
    run_op(&r_vu,  op_vu);
    run_op(&r_mul, op_mulmod_target);
    run_op(&r_mulkv, op_mulmod_kv);
    run_op(&r_mod, op_mod);
    run_op(&r_fin, op_final);

    printf("\n  %-46s %10s %12s\n", "operation", "time(min)", "peak heap");
    printf("  %-46s %10.3f %12zu\n", "exptmod g^x  (512-bit)  get_verifier", r_ver.ms, r_ver.peak_bytes);
    printf("  %-46s %10.3f %12zu\n", "exptmod g^b  (256-bit)  get_public", r_pub.ms, r_pub.peak_bytes);
    printf("  %-46s %10.3f %12zu\n", "exptmod v^u  (512-bit)  compute_key #1", r_vu.ms, r_vu.peak_bytes);
    printf("  %-46s %10.3f %12zu\n", "exptmod x^b  (256-bit)  compute_key #2", r_fin.ms, r_fin.peak_bytes);
    printf("  %-46s %10.3f %12zu\n", "mulmod(A,v^u,N)          srp.c:671", r_mul.ms, r_mul.peak_bytes);
    printf("  %-46s %10.3f %12zu\n", "mulmod(k,v,N)            srp.c:530", r_mulkv.ms, r_mulkv.peak_bytes);
    printf("  %-46s %10.3f %12zu\n", "mod(i,N)                srp.c:532", r_mod.ms, r_mod.peak_bytes);

    total_exptmod = r_ver.ms + r_pub.ms + r_vu.ms + r_fin.ms;
    p03 = r_mul.ms + r_mulkv.ms + r_mod.ms;
    pairing = total_exptmod + p03;

    printf("\n  ---- totals ----\n");
    printf("  all 4 exptmods                 : %10.3f ms\n", total_exptmod);
    printf("  3x mulmod/mod  (P0-3 target)    : %10.3f ms  (%.2f%% of exptmods)\n",
           p03, 100.0 * p03 / total_exptmod);
    printf("  full pairing cost (host)        : %10.3f ms\n", pairing);

    peak_all = r_ver.peak_bytes > r_vu.peak_bytes ? r_ver.peak_bytes : r_vu.peak_bytes;
    if (r_pub.peak_bytes > peak_all) peak_all = r_pub.peak_bytes;
    if (r_fin.peak_bytes > peak_all) peak_all = r_fin.peak_bytes;
    printf("  peak heap during any exptmod     : %10zu bytes\n", peak_all);

    mp_clear(&o_N); mp_clear(&o_g); mp_clear(&o_x); mp_clear(&o_b); mp_clear(&o_u);
    mp_clear(&o_A); mp_clear(&o_v); mp_clear(&o_vu); mp_clear(&o_out);
    mp_clear(&x); mp_clear(&b); mp_clear(&u); mp_clear(&A);
    mp_clear(&v); mp_clear(&vu); mp_clear(&prod);
    return 0;
}
