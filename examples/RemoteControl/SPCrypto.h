#ifndef SPCRYPTO_H
#define SPCRYPTO_H

// Crypto helpers for the remote control protocol. The ESP8266 core ships BearSSL, which is used there and on a PC for
// testing. The ESP32 core has mbedTLS instead (HMAC and AES-GCM, with hardware acceleration), which from core 4.0 on is only
// reached through the PSA API, and X25519 comes from SPCurve25519.h. All of them give the same bytes. Nothing here touches the hardware.

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#if defined(ESP32) && __has_include(<mbedtls/gcm.h>)
#include <mbedtls/gcm.h>
#include <mbedtls/md.h>

#include "SPCurve25519.h"
#define SPX_MBEDTLS 1
#elif defined(ESP32) || defined(SPX_PSA)
#include <psa/crypto.h>

#include "SPCurve25519.h"
#undef SPX_PSA
#define SPX_PSA 1
#elif defined(ESP8266)
#include <bearssl/bearssl.h>
#else
#include <bearssl.h>
#endif

namespace spx
{
static const size_t kKeySize = 16;
static const size_t kTagSize = 16;
static const size_t kNonceSize = 12;

#if defined(SPX_PSA)
/**
 * @brief Hands a key to the PSA library. Release it with psa_destroy_key().
 */
inline psa_key_id_t psaKey(const uint8_t *key, size_t len, psa_key_type_t type, psa_algorithm_t alg, psa_key_usage_t usage)
{
    psa_crypto_init();
    psa_key_attributes_t attr = PSA_KEY_ATTRIBUTES_INIT;
    psa_set_key_type(&attr, type);
    psa_set_key_algorithm(&attr, alg);
    psa_set_key_usage_flags(&attr, usage);
    psa_key_id_t id = PSA_KEY_ID_NULL;
    psa_import_key(&attr, key, len, &id);
    return id;
}
#endif

/**
 * @brief HMAC-SHA256 over several pieces of data.
 * @param out 32 bytes.
 */
inline void hmacSha256(const uint8_t *key, size_t keyLen, const uint8_t *const *parts, const size_t *lens, int count, uint8_t *out)
{
#if defined(SPX_MBEDTLS)
    mbedtls_md_context_t ctx;
    mbedtls_md_init(&ctx);
    mbedtls_md_setup(&ctx, mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), 1);
    mbedtls_md_hmac_starts(&ctx, key, keyLen);
    for (int i = 0; i < count; i++)
        if (lens[i])
            mbedtls_md_hmac_update(&ctx, parts[i], lens[i]);
    mbedtls_md_hmac_finish(&ctx, out);
    mbedtls_md_free(&ctx);
#elif defined(SPX_PSA)
    const psa_algorithm_t alg = PSA_ALG_HMAC(PSA_ALG_SHA_256);
    psa_key_id_t id = psaKey(key, keyLen, PSA_KEY_TYPE_HMAC, alg, PSA_KEY_USAGE_SIGN_MESSAGE);
    psa_mac_operation_t op = PSA_MAC_OPERATION_INIT;
    bool ok = psa_mac_sign_setup(&op, id, alg) == PSA_SUCCESS;
    for (int i = 0; ok && i < count; i++)
        ok = !lens[i] || psa_mac_update(&op, parts[i], lens[i]) == PSA_SUCCESS;
    size_t made = 0;
    ok = ok && psa_mac_sign_finish(&op, out, 32, &made) == PSA_SUCCESS && made == 32;
    psa_mac_abort(&op);
    psa_destroy_key(id);
    if (!ok)
        psa_generate_random(out, 32);
#else
    br_hmac_key_context kc;
    br_hmac_key_init(&kc, &br_sha256_vtable, key, keyLen);
    br_hmac_context ctx;
    br_hmac_init(&ctx, &kc, 0);
    for (int i = 0; i < count; i++)
        br_hmac_update(&ctx, parts[i], lens[i]);
    br_hmac_out(&ctx, out);
#endif
}

/**
 * @brief Derives the key for one direction of a session.
 * @param label "SPX1c2s" for client to device, "SPX1s2c" for device to client.
 * @param out 16 bytes.
 */
inline void deriveKey(const uint8_t *master, const char *label, const uint8_t *clientNonce, const uint8_t *serverNonce,
                      const uint8_t *sid, uint8_t *out)
{
    const uint8_t *parts[4] = {(const uint8_t *)label, clientNonce, serverNonce, sid};
    const size_t lens[4] = {strlen(label), 8, 8, 4};
    uint8_t mac[32];
    hmacSha256(master, kKeySize, parts, lens, 4, mac);
    memcpy(out, mac, kKeySize);
}

static const size_t kPinDigits = 6;
static const size_t kPointSize = 32;
static const size_t kProofSize = 16;

/**
 * @brief X25519 (RFC 7748): multiplies a point by a private scalar.
 * @param scalar 32 bytes as in RFC 7748 (little endian), clamped here. BearSSL wants it big endian, which is handled here.
 * @param point 32 bytes, the little endian u coordinate. Use nine followed by zeros for the base point.
 * @param out 32 bytes.
 * @return False if the result is the all zero point (a bad peer key).
 */
inline bool x25519(const uint8_t *scalar, const uint8_t *point, uint8_t *out)
{
#if defined(SPX_MBEDTLS) || defined(SPX_PSA)
    uint8_t buf[kPointSize];
    curve25519::scalarMult(buf, scalar, point);
    uint8_t any = 0;
    for (size_t i = 0; i < kPointSize; i++)
        any |= buf[i];
    memcpy(out, buf, kPointSize);
    return any != 0;
#else
    const br_ec_impl *ec = &br_ec_c25519_m15;
    uint8_t buf[kPointSize], k[kPointSize];
    memcpy(buf, point, kPointSize);
    for (size_t i = 0; i < kPointSize; i++)
        k[i] = scalar[kPointSize - 1 - i];
    bool ok = ec->mul(buf, kPointSize, k, kPointSize, BR_EC_curve25519) == 1;
    memset(k, 0, sizeof(k));
    if (!ok)
        return false;
    uint8_t any = 0;
    for (size_t i = 0; i < kPointSize; i++)
        any |= buf[i];
    memcpy(out, buf, kPointSize);
    return any != 0;
#endif
}

/**
 * @brief The public key of a private scalar.
 */
inline bool x25519Public(const uint8_t *scalar, uint8_t *out)
{
    uint8_t base[kPointSize] = {9};
    return x25519(scalar, base, out);
}

/**
 * @brief The key both sides of a pairing exchange arrive at, tied to both public keys.
 * @param out 32 bytes.
 */
inline void pairKey(const uint8_t *shared, const uint8_t *clientPub, const uint8_t *devicePub, uint8_t *out)
{
    static const char label[] = "SPX1pair";
    const uint8_t *parts[3] = {(const uint8_t *)label, clientPub, devicePub};
    const size_t lens[3] = {sizeof(label) - 1, kPointSize, kPointSize};
    hmacSha256(shared, kPointSize, parts, lens, 3, out);
}

/**
 * @brief One of the three values that depend on the PIN: "SPX1app" proves the app knows it, "SPX1mask" hides the key and
 * "SPX1dev" proves the device knows it.
 * @param extra Data that is covered too (the masked key for "SPX1dev"), or null.
 * @param out 32 bytes.
 */
inline void pinMac(const uint8_t *pairKeyBytes, const char *label, const char *pin, const uint8_t *extra, size_t extraLen,
                   uint8_t *out)
{
    const uint8_t *parts[3] = {(const uint8_t *)label, (const uint8_t *)pin, extra};
    const size_t lens[3] = {strlen(label), kPinDigits, extra ? extraLen : 0};
    hmacSha256(pairKeyBytes, kPointSize, parts, lens, 3, out);
}

/**
 * @brief Encrypts data in place with AES-128-GCM and writes the 16 byte tag.
 * @param tag Has to follow the data directly, as in a packet.
 */
inline void gcmSeal(const uint8_t *key, const uint8_t *nonce, const uint8_t *aad, size_t aadLen, uint8_t *data, size_t len,
                    uint8_t *tag)
{
#if defined(SPX_MBEDTLS)
    mbedtls_gcm_context gc;
    mbedtls_gcm_init(&gc);
    mbedtls_gcm_setkey(&gc, MBEDTLS_CIPHER_ID_AES, key, (unsigned int)(kKeySize * 8));
    mbedtls_gcm_crypt_and_tag(&gc, MBEDTLS_GCM_ENCRYPT, len, nonce, kNonceSize, aad, aadLen, data, data, kTagSize, tag);
    mbedtls_gcm_free(&gc);
#elif defined(SPX_PSA)
    psa_key_id_t id = psaKey(key, kKeySize, PSA_KEY_TYPE_AES, PSA_ALG_GCM, PSA_KEY_USAGE_ENCRYPT);
    size_t made = 0;
    bool ok = tag == data + len && psa_aead_encrypt(id, PSA_ALG_GCM, nonce, kNonceSize, aad, aadLen, data, len, data, len + kTagSize,
                                                    &made) == PSA_SUCCESS;
    psa_destroy_key(id);
    if (!ok)
    {
        memset(data, 0, len);
        memset(tag, 0, kTagSize);
    }
#else
    br_aes_ct_ctr_keys bc;
    br_aes_ct_ctr_init(&bc, key, kKeySize);
    br_gcm_context gc;
    br_gcm_init(&gc, &bc.vtable, &br_ghash_ctmul32);
    br_gcm_reset(&gc, nonce, kNonceSize);
    br_gcm_aad_inject(&gc, aad, aadLen);
    br_gcm_flip(&gc);
    br_gcm_run(&gc, 1, data, len);
    br_gcm_get_tag(&gc, tag);
#endif
}

/**
 * @brief Decrypts data in place and checks the tag, which has to follow the data directly.
 * @return False if the packet was not made with this key. The data is wiped in that case.
 */
inline bool gcmOpen(const uint8_t *key, const uint8_t *nonce, const uint8_t *aad, size_t aadLen, uint8_t *data, size_t len,
                    const uint8_t *tag)
{
#if defined(SPX_MBEDTLS)
    mbedtls_gcm_context gc;
    mbedtls_gcm_init(&gc);
    mbedtls_gcm_setkey(&gc, MBEDTLS_CIPHER_ID_AES, key, (unsigned int)(kKeySize * 8));
    bool ok = mbedtls_gcm_auth_decrypt(&gc, len, nonce, kNonceSize, aad, aadLen, tag, kTagSize, data, data) == 0;
    mbedtls_gcm_free(&gc);
    if (!ok)
        memset(data, 0, len);
    return ok;
#elif defined(SPX_PSA)
    psa_key_id_t id = psaKey(key, kKeySize, PSA_KEY_TYPE_AES, PSA_ALG_GCM, PSA_KEY_USAGE_DECRYPT);
    size_t made = 0;
    bool ok = tag == data + len && psa_aead_decrypt(id, PSA_ALG_GCM, nonce, kNonceSize, aad, aadLen, data, len + kTagSize, data, len,
                                                    &made) == PSA_SUCCESS && made == len;
    psa_destroy_key(id);
    if (!ok)
        memset(data, 0, len);
    return ok;
#else
    br_aes_ct_ctr_keys bc;
    br_aes_ct_ctr_init(&bc, key, kKeySize);
    br_gcm_context gc;
    br_gcm_init(&gc, &bc.vtable, &br_ghash_ctmul32);
    br_gcm_reset(&gc, nonce, kNonceSize);
    br_gcm_aad_inject(&gc, aad, aadLen);
    br_gcm_flip(&gc);
    br_gcm_run(&gc, 0, data, len);
    if (br_gcm_check_tag(&gc, tag) == 1)
        return true;
    memset(data, 0, len);
    return false;
#endif
}

/**
 * @brief Compares two byte strings without leaking where they differ.
 */
inline bool sameBytes(const uint8_t *a, const uint8_t *b, size_t n)
{
    uint8_t diff = 0;
    for (size_t i = 0; i < n; i++)
        diff |= (uint8_t)(a[i] ^ b[i]);
    return diff == 0;
}

/**
 * @brief Writes a 16 byte key as 26 base32 characters in groups of 4, for example ABCD-EFGH-IJKL-MNOP-QRST-UVWX-YZ.
 * @param out At least 33 bytes.
 */
inline void keyToCode(const uint8_t *key, char *out)
{
    static const char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";
    uint32_t acc = 0;
    int bits = 0, chars = 0, o = 0;
    for (size_t i = 0; i < kKeySize; i++)
    {
        acc = (acc << 8) | key[i];
        bits += 8;
        while (bits >= 5)
        {
            if (chars && chars % 4 == 0)
                out[o++] = '-';
            out[o++] = alphabet[(acc >> (bits - 5)) & 31];
            bits -= 5;
            chars++;
        }
    }
    if (bits > 0)
    {
        if (chars && chars % 4 == 0)
            out[o++] = '-';
        out[o++] = alphabet[(acc << (5 - bits)) & 31];
    }
    out[o] = 0;
}

/**
 * @brief Reads a code written by keyToCode(). Dashes, spaces and lower case are accepted.
 * @return False if the text is not a valid code.
 */
inline bool codeToKey(const char *code, uint8_t *key)
{
    uint32_t acc = 0;
    int bits = 0;
    size_t o = 0, chars = 0;
    for (const char *p = code; *p; p++)
    {
        char c = *p;
        int v;
        if (c >= 'a' && c <= 'z')
            c = (char)(c - 32);
        if (c >= 'A' && c <= 'Z')
            v = c - 'A';
        else if (c >= '2' && c <= '7')
            v = c - '2' + 26;
        else if (c == '-' || c == ' ')
            continue;
        else
            return false;
        chars++;
        acc = (acc << 5) | (uint32_t)v;
        bits += 5;
        if (bits >= 8)
        {
            if (o < kKeySize)
                key[o++] = (uint8_t)(acc >> (bits - 8));
            bits -= 8;
        }
    }
    return chars == 26 && o == kKeySize;
}

}

#endif
