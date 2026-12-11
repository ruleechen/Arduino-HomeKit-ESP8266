/* End to end test of the ed25519 signing and verification used by the
 * pairing handshake.
 *
 * This mirrors what the iPhone does during pairing:
 *
 *   pair setup step 3: the controller signs
 *       DeviceX || Identifier || ControllerPublicKey
 *       and the accessory verifies it.
 *
 *   pair verify step 2: the controller signs
 *       ControllerPublicKey || Identifier || AccessoryPublicKey
 *       and the accessory verifies it.
 *
 * The accessory signs with its own key in pair setup step 3, so the
 * signing path is exercised as well.
 *
 * The test builds with the same settings as the firmware
 * (NO_CURVED25519_128BIT -> int32_t fe[10], like the ESP8266).
 *
 * See README.md for the recorded results.
 */
#include <wolfssl/wolfcrypt/settings.h>
#include <wolfssl/wolfcrypt/ed25519.h>
#include <wolfssl/wolfcrypt/random.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define KEY_SIZE   ED25519_KEY_SIZE
#define PUB_SIZE   ED25519_PUB_KEY_SIZE
#define SIG_SIZE   ED25519_SIG_SIZE

static int g_failures = 0;

static void check(const char *what, int ok) {
    printf("%-58s %s\n", what, ok ? "ok" : "FAILED");
    if (!ok) g_failures++;
}

/* The signature over msg must be accepted, and a modified message or a
 * modified signature must be rejected. */
static void check_verify(ed25519_key *pub, const byte *msg, size_t msg_len,
                         const byte *sig) {
    int stat = 0;
    int r;

    r = wc_ed25519_verify_msg(sig, SIG_SIZE, msg, (word32)msg_len, &stat, pub);
    check("valid signature is accepted", r == 0 && stat == 1);

    /* flip one bit of the message */
    {
        byte *bad = (byte *)malloc(msg_len);
        int r2, stat2 = 0;
        memcpy(bad, msg, msg_len);
        bad[0] ^= 1;
        r2 = wc_ed25519_verify_msg(sig, SIG_SIZE, bad, (word32)msg_len,
                                   &stat2, pub);
        check("modified message is rejected", r2 != 0 || stat2 != 1);
        free(bad);
    }

    /* flip one bit of the signature */
    {
        byte bad[SIG_SIZE];
        int r2, stat2 = 0;
        memcpy(bad, sig, SIG_SIZE);
        bad[0] ^= 1;
        r2 = wc_ed25519_verify_msg(bad, SIG_SIZE, msg, (word32)msg_len,
                                   &stat2, pub);
        check("modified signature is rejected", r2 != 0 || stat2 != 1);
    }
}

int main(void) {
    WC_RNG rng;
    ed25519_key accessory_key, controller_key, imported;
    byte accessory_pub[PUB_SIZE], controller_pub[PUB_SIZE];
    word32 len;
    byte device_x[32];
    byte identifier[] = "CF87DA6B-7078-44BB-AC04-27B6F2B26D37";
    size_t identifier_len = sizeof(identifier) - 1;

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
    printf("\n");

    if (wc_ed25519_init(&accessory_key) != 0 ||
        wc_ed25519_init(&controller_key) != 0 ||
        wc_ed25519_init(&imported) != 0) {
        printf("wc_ed25519_init failed\n");
        return 1;
    }

    if (wc_ed25519_make_key(&rng, KEY_SIZE, &accessory_key) != 0 ||
        wc_ed25519_make_key(&rng, KEY_SIZE, &controller_key) != 0) {
        printf("wc_ed25519_make_key failed\n");
        return 1;
    }

    len = sizeof(accessory_pub);
    if (wc_ed25519_export_public(&accessory_key, accessory_pub, &len) != 0) {
        printf("export accessory public key failed\n");
        return 1;
    }
    len = sizeof(controller_pub);
    if (wc_ed25519_export_public(&controller_key, controller_pub, &len) != 0) {
        printf("export controller public key failed\n");
        return 1;
    }

    /* The accessory imports the controller public key from the TLV value,
     * exactly like src/crypto.c crypto_ed25519_import_public_key does. */
    if (wc_ed25519_import_public(controller_pub, PUB_SIZE, &imported) != 0) {
        printf("wc_ed25519_import_public failed\n");
        return 1;
    }

    /* ---- pair setup step 3: the controller proves itself ---- */
    {
        byte info[32 + sizeof(identifier) + PUB_SIZE];
        byte sig[SIG_SIZE];
        word32 sig_len = sizeof(sig);
        size_t off = 0;

        memset(device_x, 0xa5, sizeof(device_x));
        memcpy(info + off, device_x, sizeof(device_x)); off += sizeof(device_x);
        memcpy(info + off, identifier, identifier_len); off += identifier_len;
        memcpy(info + off, controller_pub, PUB_SIZE); off += PUB_SIZE;

        check("pair setup: controller signs the proof",
              wc_ed25519_sign_msg(info, (word32)off, sig, &sig_len,
                                  &controller_key) == 0);
        check_verify(&imported, info, off, sig);
    }

    /* ---- pair verify step 2: the controller proves itself again ---- */
    {
        byte info[PUB_SIZE + sizeof(identifier) + PUB_SIZE];
        byte sig[SIG_SIZE];
        word32 sig_len = sizeof(sig);
        size_t off = 0;

        memcpy(info + off, controller_pub, PUB_SIZE); off += PUB_SIZE;
        memcpy(info + off, identifier, identifier_len); off += identifier_len;
        memcpy(info + off, accessory_pub, PUB_SIZE); off += PUB_SIZE;

        check("pair verify: controller signs the proof",
              wc_ed25519_sign_msg(info, (word32)off, sig, &sig_len,
                                  &controller_key) == 0);
        check_verify(&imported, info, off, sig);
    }

    /* ---- the accessory signs its own proof in pair setup step 3 ---- */
    {
        byte info[32 + sizeof(identifier) + PUB_SIZE];
        byte sig[SIG_SIZE];
        word32 sig_len = sizeof(sig);
        ed25519_key accessory_imported;
        size_t off = 0;

        if (wc_ed25519_init(&accessory_imported) != 0) {
            printf("init failed\n");
            return 1;
        }
        if (wc_ed25519_import_public(accessory_pub, PUB_SIZE,
                                     &accessory_imported) != 0) {
            printf("import failed\n");
            return 1;
        }

        memcpy(info + off, device_x, sizeof(device_x)); off += sizeof(device_x);
        memcpy(info + off, identifier, identifier_len); off += identifier_len;
        memcpy(info + off, accessory_pub, PUB_SIZE); off += PUB_SIZE;

        check("pair setup: accessory signs its proof",
              wc_ed25519_sign_msg(info, (word32)off, sig, &sig_len,
                                  &accessory_key) == 0);
        check_verify(&accessory_imported, info, off, sig);
        wc_ed25519_free(&accessory_imported);
    }

    printf("\n%s (%d failure%s)\n", g_failures ? "FAILED" : "PASSED",
           g_failures, g_failures == 1 ? "" : "s");

    wc_ed25519_free(&accessory_key);
    wc_ed25519_free(&controller_key);
    wc_ed25519_free(&imported);
    return g_failures ? 1 : 0;
}
