/* psa_bench.c
 *
 * Copyright (C) 2026 wolfSSL Inc.
 *
 * This file is part of wolfssl-examples.
 *
 * wolfssl-examples is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * wolfssl-examples is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1335, USA
 */

/*
 * A benchmark of the PSA Crypto API.
 *
 * Everything here is a call to the PSA Crypto API, with nothing of wolfSSL,
 * Mbed TLS or Zephyr in it: the same file is built for each PSA Crypto
 * provider, and the provider is the only difference between the builds.
 *
 * Each result is a line in the format of the wolfCrypt benchmark, so what
 * reads that reads this: ../bench_dash.py and ../bench_tui.py.
 *
 *   AES-128-CBC-enc            11 MiB took 1.001 seconds,   11.073 MiB/s
 *   RSA     2048     sign        14 ops took 1.050 sec, avg 75.000 ms, ...
 *
 * An algorithm the provider does not have gets a line that says so.
 *
 * Symmetric algorithms run on BLOCK_SIZE bytes at a time. The ciphers, hashes
 * and MACs are one long multipart operation, so their results are the speed
 * of the algorithm alone. The AEADs are one single-part call for each block,
 * as a TLS record is, so their results include setting up the key.
 *
 * Public key algorithms are measured as they are used:
 *   key gen  generates a key pair and exports its public key, as the one who
 *            generates a key pair has to. A provider is free to leave the
 *            work of the public key until it is asked for.
 *   verify   and ML-KEM encap have the public key alone, imported, as the
 *            other side does. sign, agree and decap have the key pair.
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <psa/crypto.h>

#include "bench.h"
#include "rsa_key.h"

/* Bytes of each symmetric operation, as the wolfCrypt benchmark has with
 * BENCH_EMBEDDED */
#define BLOCK_SIZE      1024u
/* Each benchmark runs for at least this long */
#define BENCH_SECONDS   1.0
/* Symmetric operations between looks at the clock */
#define SYM_PER_CHECK   8u

#define AEAD_NONCE_SIZE 12u
#ifndef AEAD_AAD_SIZE
#define AEAD_AAD_SIZE   13u     /* as the header of a TLS record */
#endif
#define AEAD_TAG_SIZE   16u

/* The largest of what the benchmark handles: an ML-DSA-87 signature, an
 * ML-KEM-1024 ciphertext, an ML-DSA-87 public key */
#define SIG_MAX         4627u
#define KEM_CT_MAX      1568u
#define PUB_MAX         2592u

static uint8_t bench_in[BLOCK_SIZE];
static uint8_t bench_out[BLOCK_SIZE + 64u];
static uint8_t bench_tmp[BLOCK_SIZE + 64u];
static uint8_t bench_sig[SIG_MAX];
static uint8_t bench_pub[PUB_MAX];
#ifdef PSA_ALG_ML_KEM
static uint8_t bench_ct[KEM_CT_MAX];
#endif

static const uint8_t bench_key[64] = {
    0x01, 0x23, 0x45, 0x67, 0x89, 0xab, 0xcd, 0xef,
    0xfe, 0xde, 0xba, 0x98, 0x76, 0x54, 0x32, 0x10,
    0x89, 0xab, 0xcd, 0xef, 0x01, 0x23, 0x45, 0x67,
    0xf0, 0xf1, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7,
    0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f,
    0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17,
    0x18, 0x19, 0x1a, 0x1b, 0x1c, 0x1d, 0x1e, 0x1f,
    0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27
};

static const uint8_t bench_iv[16] = {
    0x12, 0x34, 0x56, 0x78, 0x90, 0xab, 0xcd, 0xef,
    0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01
};

/* What is signed: a SHA-512 sized hash, of which a signature takes as much
 * as its own hash is long */
static const uint8_t bench_hash[64] = {
    0x6b, 0x86, 0xb2, 0x73, 0xff, 0x34, 0xfc, 0xe1,
    0x9d, 0x6b, 0x80, 0x4e, 0xff, 0x5a, 0x3f, 0x57,
    0x47, 0xad, 0xa4, 0xea, 0xa2, 0x2f, 0x1d, 0x49,
    0xc0, 0x1e, 0x52, 0xdd, 0xb7, 0x87, 0x5b, 0x4b,
    0xd4, 0x73, 0x5e, 0x3a, 0x26, 0x5e, 0x16, 0xee,
    0xe0, 0x3f, 0x59, 0x71, 0x8b, 0x9b, 0x5d, 0x03,
    0x01, 0x9c, 0x07, 0xd8, 0xb6, 0xc5, 0x1f, 0x90,
    0xda, 0x3a, 0x66, 0x6e, 0xec, 0x13, 0xab, 0x35
};

/* ----- Results ------------------------------------------------------------ */

/* Says why there is no result. Returns 1 if the call succeeded. */
static int bench_ok(psa_status_t status, const char *name)
{
    if (status == PSA_SUCCESS) {
        return 1;
    }
    if (status == PSA_ERROR_NOT_SUPPORTED) {
        printf("%-24s not available from %s\n", name, provider_name());
    }
    else {
        printf("%-24s failed, PSA status %d\n", name, (int)status);
    }
    return 0;
}

#if !defined(PSA_ALG_ML_KEM) || !defined(PSA_ALG_ML_DSA)
/* For what the provider has no PSA Crypto API for at all */
static void bench_missing(const char *name)
{
    if (bench_wanted(name)) {
        (void)bench_ok(PSA_ERROR_NOT_SUPPORTED, name);
    }
}
#endif

/* A result in bytes a second, for count operations on BLOCK_SIZE bytes */
static void show_bytes(const char *name, uint32_t count, double seconds)
{
    double      total = (double)count * BLOCK_SIZE / 1024.0;
    const char *unit = "KiB";

    if (total > 1024.0) {
        total /= 1024.0;
        unit = "MiB";
    }
    printf("%-24s %5.0f %s took %5.3f seconds, %8.3f %s/s\n", name, total,
           unit, seconds, total / seconds, unit);
    bench_result_shown();
}

/* A result in operations a second */
static void show_ops(const char *algo, int strength, const char *what,
                     uint32_t count, double seconds)
{
    printf("%-6s %5d %8s    %6lu ops took %5.3f sec, avg %5.3f ms, "
           "%.3f ops/sec\n", algo, strength, what, (unsigned long)count,
           seconds, seconds * 1000.0 / count, count / seconds);
    bench_result_shown();
}

/* Runs call until BENCH_SECONDS have passed or it fails, looking at the clock
 * every per_check calls. Sets status, count and seconds. */
#define BENCH_LOOP(per_check, call)                                         \
    do {                                                                    \
        double   bench_start = bench_now();                                 \
        uint32_t bench_i;                                                   \
        count = 0;                                                          \
        do {                                                                \
            for (bench_i = 0; bench_i < (per_check) &&                      \
                    status == PSA_SUCCESS; bench_i++) {                     \
                status = (call);                                            \
            }                                                               \
            count += bench_i;                                               \
            seconds = bench_now() - bench_start;                            \
        } while (status == PSA_SUCCESS && seconds < BENCH_SECONDS);         \
    } while (0)

/* ----- Symmetric ---------------------------------------------------------- */

static psa_status_t import_key(psa_key_type_t type, size_t bits,
                               psa_key_usage_t usage, psa_algorithm_t alg,
                               psa_key_id_t *key)
{
    psa_key_attributes_t attributes = PSA_KEY_ATTRIBUTES_INIT;

    psa_set_key_type(&attributes, type);
    psa_set_key_bits(&attributes, bits);
    psa_set_key_usage_flags(&attributes, usage);
    psa_set_key_algorithm(&attributes, alg);
    return psa_import_key(&attributes, bench_key, bits / 8u, key);
}

static void bench_rng(void)
{
    psa_status_t status = PSA_SUCCESS;
    uint32_t     count;
    double       seconds;

    if (!bench_wanted("RNG")) {
        return;
    }

    BENCH_LOOP(SYM_PER_CHECK, psa_generate_random(bench_out, BLOCK_SIZE));
    if (bench_ok(status, "RNG")) {
        show_bytes("RNG", count, seconds);
    }
}

/* A cipher with no authentication, as one long multipart operation */
static void bench_cipher(const char *name, psa_algorithm_t alg, size_t bits,
                         int decrypt)
{
    psa_cipher_operation_t operation = PSA_CIPHER_OPERATION_INIT;
    psa_key_id_t           key = 0;
    psa_status_t           status;
    size_t                 length;
    uint32_t               count = 0;
    double                 seconds = 0;

    if (!bench_wanted(name)) {
        return;
    }
    status = import_key(PSA_KEY_TYPE_AES, bits,
                        PSA_KEY_USAGE_ENCRYPT | PSA_KEY_USAGE_DECRYPT, alg,
                        &key);
    if (status == PSA_SUCCESS) {
        status = decrypt ? psa_cipher_decrypt_setup(&operation, key, alg) :
                           psa_cipher_encrypt_setup(&operation, key, alg);
    }
    if (status == PSA_SUCCESS) {
        status = psa_cipher_set_iv(&operation, bench_iv, sizeof(bench_iv));
    }
    if (status == PSA_SUCCESS) {
        BENCH_LOOP(SYM_PER_CHECK,
            psa_cipher_update(&operation, bench_in, BLOCK_SIZE, bench_out,
                              sizeof(bench_out), &length));
    }
    (void)psa_cipher_abort(&operation);
    (void)psa_destroy_key(key);

    if (bench_ok(status, name)) {
        show_bytes(name, count, seconds);
    }
}

/* An AEAD, as a single-part call for each block */
static void bench_aead(const char *name, psa_key_type_t type,
                       psa_algorithm_t alg, size_t bits, int decrypt)
{
    psa_key_id_t key = 0;
    psa_status_t status;
    size_t       length = 0;
    size_t       out_length;
    uint32_t     count = 0;
    double       seconds = 0;

    if (!bench_wanted(name)) {
        return;
    }
    status = import_key(type, bits,
                        PSA_KEY_USAGE_ENCRYPT | PSA_KEY_USAGE_DECRYPT, alg,
                        &key);
    if (status == PSA_SUCCESS && decrypt) {
        /* Something to decrypt */
        status = psa_aead_encrypt(key, alg, bench_iv, AEAD_NONCE_SIZE,
                                  bench_key, AEAD_AAD_SIZE, bench_in,
                                  BLOCK_SIZE, bench_tmp, sizeof(bench_tmp),
                                  &length);
    }
    if (status == PSA_SUCCESS && decrypt) {
        BENCH_LOOP(SYM_PER_CHECK,
            psa_aead_decrypt(key, alg, bench_iv, AEAD_NONCE_SIZE, bench_key,
                             AEAD_AAD_SIZE, bench_tmp, length, bench_out,
                             sizeof(bench_out), &out_length));
    }
    else if (status == PSA_SUCCESS) {
        BENCH_LOOP(SYM_PER_CHECK,
            psa_aead_encrypt(key, alg, bench_iv, AEAD_NONCE_SIZE, bench_key,
                             AEAD_AAD_SIZE, bench_in, BLOCK_SIZE, bench_out,
                             sizeof(bench_out), &out_length));
    }
    (void)psa_destroy_key(key);

    if (bench_ok(status, name)) {
        show_bytes(name, count, seconds);
    }
}

/* A hash, as one long multipart operation */
static void bench_hash_alg(const char *name, psa_algorithm_t alg)
{
    psa_hash_operation_t operation = PSA_HASH_OPERATION_INIT;
    psa_status_t         status;
    uint32_t             count = 0;
    double               seconds = 0;

    if (!bench_wanted(name)) {
        return;
    }
    status = psa_hash_setup(&operation, alg);
    if (status == PSA_SUCCESS) {
        BENCH_LOOP(SYM_PER_CHECK,
            psa_hash_update(&operation, bench_in, BLOCK_SIZE));
    }
    (void)psa_hash_abort(&operation);

    if (bench_ok(status, name)) {
        show_bytes(name, count, seconds);
    }
}

/* A MAC, as one long multipart operation */
static void bench_mac(const char *name, psa_key_type_t type,
                      psa_algorithm_t alg, size_t bits)
{
    psa_mac_operation_t operation = PSA_MAC_OPERATION_INIT;
    psa_key_id_t        key = 0;
    psa_status_t        status;
    uint32_t            count = 0;
    double              seconds = 0;

    if (!bench_wanted(name)) {
        return;
    }
    status = import_key(type, bits, PSA_KEY_USAGE_SIGN_MESSAGE, alg, &key);
    if (status == PSA_SUCCESS) {
        status = psa_mac_sign_setup(&operation, key, alg);
    }
    if (status == PSA_SUCCESS) {
        BENCH_LOOP(SYM_PER_CHECK,
            psa_mac_update(&operation, bench_in, BLOCK_SIZE));
    }
    (void)psa_mac_abort(&operation);
    (void)psa_destroy_key(key);

    if (bench_ok(status, name)) {
        show_bytes(name, count, seconds);
    }
}

/* ----- Self test ---------------------------------------------------------- */

/* A check of each symmetric algorithm before it is measured, so that a
 * result is not the speed of a wrong answer: one operation on bench_in with
 * the keys above, and 8 bytes of what comes out against what it has to be.
 * The public key benchmarks check themselves, as every verify, agree and
 * decapsulate has to succeed. */

enum { CHECK_HASH, CHECK_MAC, CHECK_CIPHER, CHECK_AEAD };

typedef struct {
    const char     *name;
    uint8_t         kind;
    psa_key_type_t  type;
    psa_algorithm_t alg;
    uint16_t        bits;
    uint8_t         expected[8];    /* the first 8 bytes of a hash or MAC,
                                     * the last 8 of a ciphertext or tag */
} bench_check_t;

static const bench_check_t bench_checks[] = {
    { "SHA-256", CHECK_HASH, 0, PSA_ALG_SHA_256, 0,
      { 0x78, 0x5b, 0x07, 0x51, 0xfc, 0x2c, 0x53, 0xdc } },
    { "SHA-384", CHECK_HASH, 0, PSA_ALG_SHA_384, 0,
      { 0x55, 0xfd, 0x17, 0xee, 0xb1, 0x61, 0x1f, 0x91 } },
    { "SHA-512", CHECK_HASH, 0, PSA_ALG_SHA_512, 0,
      { 0x37, 0xf6, 0x52, 0xbe, 0x86, 0x7f, 0x28, 0xed } },
    { "SHA3-256", CHECK_HASH, 0, PSA_ALG_SHA3_256, 0,
      { 0xb6, 0xc7, 0x06, 0x31, 0xc6, 0xff, 0x93, 0x2b } },
    { "SHA3-384", CHECK_HASH, 0, PSA_ALG_SHA3_384, 0,
      { 0xbf, 0xdb, 0x44, 0xfc, 0xb7, 0x5b, 0x4a, 0x02 } },
    { "SHA3-512", CHECK_HASH, 0, PSA_ALG_SHA3_512, 0,
      { 0xb0, 0x52, 0xfd, 0x4a, 0x09, 0xf9, 0x88, 0xbb } },
    { "HMAC-SHA256", CHECK_MAC, PSA_KEY_TYPE_HMAC,
      PSA_ALG_HMAC(PSA_ALG_SHA_256), 256,
      { 0x51, 0xaa, 0x0c, 0x07, 0x6a, 0x6a, 0x9d, 0x3e } },
    { "HMAC-SHA384", CHECK_MAC, PSA_KEY_TYPE_HMAC,
      PSA_ALG_HMAC(PSA_ALG_SHA_384), 384,
      { 0x82, 0xbf, 0xae, 0xdc, 0xae, 0x29, 0x54, 0xe0 } },
    { "HMAC-SHA512", CHECK_MAC, PSA_KEY_TYPE_HMAC,
      PSA_ALG_HMAC(PSA_ALG_SHA_512), 512,
      { 0xe8, 0xf6, 0xd4, 0xe9, 0x7b, 0x2f, 0xc1, 0x9f } },
    { "AES-128-CMAC", CHECK_MAC, PSA_KEY_TYPE_AES, PSA_ALG_CMAC, 128,
      { 0xc8, 0x18, 0xd8, 0xd9, 0x72, 0x7c, 0xa3, 0xcc } },
    { "AES-256-CMAC", CHECK_MAC, PSA_KEY_TYPE_AES, PSA_ALG_CMAC, 256,
      { 0xab, 0x25, 0x38, 0x42, 0x1d, 0x48, 0xac, 0x12 } },
    { "AES-128-CBC", CHECK_CIPHER, PSA_KEY_TYPE_AES, PSA_ALG_CBC_NO_PADDING,
      128, { 0xa6, 0x98, 0xcf, 0x34, 0xf7, 0x59, 0xbf, 0x7a } },
    { "AES-256-CBC", CHECK_CIPHER, PSA_KEY_TYPE_AES, PSA_ALG_CBC_NO_PADDING,
      256, { 0x1f, 0xfa, 0x36, 0x25, 0xf0, 0x72, 0x8c, 0xef } },
    { "AES-128-CTR", CHECK_CIPHER, PSA_KEY_TYPE_AES, PSA_ALG_CTR, 128,
      { 0x0c, 0x10, 0xc0, 0xaf, 0x5b, 0x70, 0xdd, 0x22 } },
    { "AES-256-CTR", CHECK_CIPHER, PSA_KEY_TYPE_AES, PSA_ALG_CTR, 256,
      { 0x1d, 0xc0, 0x33, 0x4c, 0x54, 0xdb, 0xcd, 0x17 } },
    { "AES-128-GCM", CHECK_AEAD, PSA_KEY_TYPE_AES, PSA_ALG_GCM, 128,
      { 0xf5, 0xed, 0x06, 0x94, 0x79, 0x4d, 0x25, 0x2c } },
    { "AES-256-GCM", CHECK_AEAD, PSA_KEY_TYPE_AES, PSA_ALG_GCM, 256,
      { 0xf0, 0xeb, 0x10, 0x83, 0x6f, 0x73, 0x15, 0x0f } },
    { "AES-CCM", CHECK_AEAD, PSA_KEY_TYPE_AES, PSA_ALG_CCM, 128,
      { 0xf7, 0xa4, 0x7c, 0x33, 0x29, 0x8b, 0xf8, 0x12 } },
    { "CHA-POLY", CHECK_AEAD, PSA_KEY_TYPE_CHACHA20,
      PSA_ALG_CHACHA20_POLY1305, 256,
      { 0x92, 0x90, 0x11, 0x26, 0xbd, 0x1b, 0x17, 0x8a } }
};

/* Leaves what there is to compare at *got */
static psa_status_t bench_check(const bench_check_t *check,
                                const uint8_t **got)
{
    psa_cipher_operation_t operation = PSA_CIPHER_OPERATION_INIT;
    psa_key_id_t           key = 0;
    psa_status_t           status = PSA_SUCCESS;
    size_t                 length = 0;
    size_t                 more = 0;

    if (check->kind != CHECK_HASH) {
        status = import_key(check->type, check->bits,
            PSA_KEY_USAGE_ENCRYPT | PSA_KEY_USAGE_SIGN_MESSAGE, check->alg,
            &key);
    }
    if (status != PSA_SUCCESS) {
        return status;
    }

    switch (check->kind) {
    case CHECK_HASH:
        status = psa_hash_compute(check->alg, bench_in, BLOCK_SIZE, bench_out,
                                  sizeof(bench_out), &length);
        *got = bench_out;
        break;
    case CHECK_MAC:
        status = psa_mac_compute(key, check->alg, bench_in, BLOCK_SIZE,
                                 bench_out, sizeof(bench_out), &length);
        *got = bench_out;
        break;
    case CHECK_CIPHER:
        status = psa_cipher_encrypt_setup(&operation, key, check->alg);
        if (status == PSA_SUCCESS) {
            status = psa_cipher_set_iv(&operation, bench_iv,
                                       sizeof(bench_iv));
        }
        if (status == PSA_SUCCESS) {
            status = psa_cipher_update(&operation, bench_in, BLOCK_SIZE,
                                       bench_out, sizeof(bench_out), &length);
        }
        if (status == PSA_SUCCESS) {
            status = psa_cipher_finish(&operation, bench_out + length,
                                       sizeof(bench_out) - length, &more);
        }
        (void)psa_cipher_abort(&operation);
        length += more;
        *got = bench_out + length - 8u;
        break;
    default:
        status = psa_aead_encrypt(key, check->alg, bench_iv, AEAD_NONCE_SIZE,
                                  bench_key, AEAD_AAD_SIZE, bench_in,
                                  BLOCK_SIZE, bench_out, sizeof(bench_out),
                                  &length);
        *got = bench_out + length - 8u;
        break;
    }
    (void)psa_destroy_key(key);

    if (status == PSA_SUCCESS && length < 8u) {
        status = PSA_ERROR_GENERIC_ERROR;
    }
    return status;
}

/* An algorithm the provider does not have is left to its benchmark to say */
static void bench_self_test(void)
{
    const uint8_t *got = bench_out;
    psa_status_t   status;
    unsigned int   passed = 0;
    unsigned int   failed = 0;
    size_t         i;

    for (i = 0; i < sizeof(bench_checks) / sizeof(bench_checks[0]); i++) {
        if (!bench_wanted(bench_checks[i].name)) {
            continue;
        }
        if (bench_checks[i].kind == CHECK_AEAD && AEAD_AAD_SIZE != 13u) {
            continue;       /* the answers are for 13 bytes */
        }
        status = bench_check(&bench_checks[i], &got);
        if (status == PSA_ERROR_NOT_SUPPORTED) {
            continue;
        }
        if (status == PSA_SUCCESS &&
                memcmp(got, bench_checks[i].expected, 8u) == 0) {
            passed++;
        }
        else {
            failed++;
            printf("%-24s gave the wrong answer, PSA status %d\n",
                   bench_checks[i].name, (int)status);
        }
    }
    printf("Self test: %u passed, %u failed\n", passed, failed);
}

/* ----- Public key --------------------------------------------------------- */

/* Generates a key pair and exports its public key */
static psa_status_t generate_and_destroy(const psa_key_attributes_t *attributes)
{
    psa_key_id_t key = 0;
    psa_status_t status = psa_generate_key(attributes, &key);
    size_t       length;

    if (status == PSA_SUCCESS) {
        status = psa_export_public_key(key, bench_pub, sizeof(bench_pub),
                                       &length);
        (void)psa_destroy_key(key);
    }
    return status;
}

/* Imports the public key of a key pair as a key of its own, as the other
 * side has it */
static psa_status_t import_public(psa_key_id_t pair, psa_key_usage_t usage,
                                  psa_algorithm_t alg, psa_key_id_t *key)
{
    psa_key_attributes_t attributes = PSA_KEY_ATTRIBUTES_INIT;
    psa_key_type_t       type;
    size_t               bits;
    size_t               length = 0;
    psa_status_t         status;

    status = psa_get_key_attributes(pair, &attributes);
    if (status != PSA_SUCCESS) {
        return status;
    }
    type = PSA_KEY_TYPE_PUBLIC_KEY_OF_KEY_PAIR(psa_get_key_type(&attributes));
    bits = psa_get_key_bits(&attributes);
    psa_reset_key_attributes(&attributes);

    status = psa_export_public_key(pair, bench_pub, sizeof(bench_pub),
                                   &length);
    if (status == PSA_SUCCESS) {
        psa_set_key_type(&attributes, type);
        psa_set_key_bits(&attributes, bits);
        psa_set_key_usage_flags(&attributes, usage);
        psa_set_key_algorithm(&attributes, alg);
        status = psa_import_key(&attributes, bench_pub, length, key);
    }
    return status;
}

/* Key generation, for every kind of key pair */
static void bench_keygen(const char *algo, int strength,
                         const psa_key_attributes_t *attributes)
{
    psa_status_t status = PSA_SUCCESS;
    uint32_t     count;
    double       seconds;
    char         name[48];

    BENCH_LOOP(1u, generate_and_destroy(attributes));
    (void)snprintf(name, sizeof(name), "%s %d key gen", algo, strength);
    if (bench_ok(status, name)) {
        show_ops(algo, strength, "key gen", count, seconds);
    }
}

/* Sign with a key pair and verify with its public key. With message set the
 * message is signed, as EdDSA and ML-DSA do, and otherwise a hash of it. */
static void bench_sign(const char *algo, int strength, psa_key_id_t key,
                       psa_algorithm_t alg, size_t length, int message)
{
    psa_key_id_t pub = 0;
    psa_status_t status = PSA_SUCCESS;
    size_t       sig_length = 0;
    uint32_t     count;
    double       seconds;
    char         name[48];

    if (message) {
        BENCH_LOOP(1u,
            psa_sign_message(key, alg, bench_hash, length, bench_sig,
                             sizeof(bench_sig), &sig_length));
    }
    else {
        BENCH_LOOP(1u,
            psa_sign_hash(key, alg, bench_hash, length, bench_sig,
                          sizeof(bench_sig), &sig_length));
    }
    (void)snprintf(name, sizeof(name), "%s %d sign", algo, strength);
    if (!bench_ok(status, name)) {
        return;
    }
    show_ops(algo, strength, "sign", count, seconds);

    status = import_public(key, message ? PSA_KEY_USAGE_VERIFY_MESSAGE :
                                          PSA_KEY_USAGE_VERIFY_HASH, alg,
                           &pub);
    if (status == PSA_SUCCESS && message) {
        BENCH_LOOP(1u,
            psa_verify_message(pub, alg, bench_hash, length, bench_sig,
                               sig_length));
    }
    else if (status == PSA_SUCCESS) {
        BENCH_LOOP(1u,
            psa_verify_hash(pub, alg, bench_hash, length, bench_sig,
                            sig_length));
    }
    (void)psa_destroy_key(pub);
    (void)snprintf(name, sizeof(name), "%s %d verify", algo, strength);
    if (bench_ok(status, name)) {
        show_ops(algo, strength, "verify", count, seconds);
    }
}

/* A key agreement with a key pair of the same kind as the peer */
static void bench_agree(const char *algo, int strength,
                        psa_key_attributes_t *attributes)
{
    psa_key_id_t key = 0;
    psa_key_id_t peer = 0;
    psa_status_t status;
    size_t       pub_length = 0;
    size_t       length;
    uint32_t     count = 0;
    double       seconds = 0;
    char         name[48];

    psa_set_key_usage_flags(attributes, PSA_KEY_USAGE_DERIVE);
    psa_set_key_algorithm(attributes, PSA_ALG_ECDH);
    status = psa_generate_key(attributes, &key);
    if (status == PSA_SUCCESS) {
        status = psa_generate_key(attributes, &peer);
    }
    if (status == PSA_SUCCESS) {
        status = psa_export_public_key(peer, bench_pub, sizeof(bench_pub),
                                       &pub_length);
    }
    if (status == PSA_SUCCESS) {
        BENCH_LOOP(1u,
            psa_raw_key_agreement(PSA_ALG_ECDH, key, bench_pub, pub_length,
                                  bench_out, sizeof(bench_out), &length));
    }
    (void)psa_destroy_key(key);
    (void)psa_destroy_key(peer);

    (void)snprintf(name, sizeof(name), "%s %d agree", algo, strength);
    if (bench_ok(status, name)) {
        show_ops(algo, strength, "agree", count, seconds);
    }
}

static void bench_rsa(void)
{
    psa_key_attributes_t attributes = PSA_KEY_ATTRIBUTES_INIT;
    psa_algorithm_t      alg = PSA_ALG_RSA_PKCS1V15_SIGN(PSA_ALG_SHA_256);
    psa_key_id_t         key = 0;
    psa_status_t         status;

    if (!bench_wanted("RSA")) {
        return;
    }
    psa_set_key_type(&attributes, PSA_KEY_TYPE_RSA_KEY_PAIR);
    psa_set_key_usage_flags(&attributes,
        PSA_KEY_USAGE_SIGN_HASH | PSA_KEY_USAGE_VERIFY_HASH);
    psa_set_key_algorithm(&attributes, alg);
    status = psa_import_key(&attributes, bench_rsa_key_2048,
                            sizeof(bench_rsa_key_2048), &key);
    if (bench_ok(status, "RSA 2048")) {
        bench_sign("RSA", 2048, key, alg, 32u, 0);
    }
    (void)psa_destroy_key(key);
}

/* A NIST curve: key generation, ECDH and ECDSA */
static void bench_ecc(const char *curve, size_t bits, psa_algorithm_t hash,
                      size_t hash_length)
{
    psa_key_attributes_t attributes = PSA_KEY_ATTRIBUTES_INIT;
    psa_algorithm_t      alg = PSA_ALG_ECDSA(hash);
    psa_key_id_t         key = 0;
    psa_status_t         status;
    char                 algo[32];

    if (!bench_wanted("ECC")) {
        return;
    }
    psa_set_key_type(&attributes,
                     PSA_KEY_TYPE_ECC_KEY_PAIR(PSA_ECC_FAMILY_SECP_R1));
    psa_set_key_bits(&attributes, bits);
    psa_set_key_usage_flags(&attributes,
        PSA_KEY_USAGE_SIGN_HASH | PSA_KEY_USAGE_VERIFY_HASH);
    psa_set_key_algorithm(&attributes, alg);

    (void)snprintf(algo, sizeof(algo), "ECC   [%15s]", curve);
    bench_keygen(algo, (int)bits, &attributes);

    status = psa_generate_key(&attributes, &key);
    (void)snprintf(algo, sizeof(algo), "ECDSA [%15s]", curve);
    if (bench_ok(status, algo)) {
        bench_sign(algo, (int)bits, key, alg, hash_length, 0);
    }
    (void)psa_destroy_key(key);

    (void)snprintf(algo, sizeof(algo), "ECDHE [%15s]", curve);
    bench_agree(algo, (int)bits, &attributes);
}

static void bench_curve25519(void)
{
    psa_key_attributes_t attributes = PSA_KEY_ATTRIBUTES_INIT;

    if (!bench_wanted("CURVE")) {
        return;
    }
    psa_set_key_type(&attributes,
                     PSA_KEY_TYPE_ECC_KEY_PAIR(PSA_ECC_FAMILY_MONTGOMERY));
    psa_set_key_bits(&attributes, 255u);
    psa_set_key_usage_flags(&attributes, PSA_KEY_USAGE_DERIVE);
    psa_set_key_algorithm(&attributes, PSA_ALG_ECDH);

    bench_keygen("CURVE", 25519, &attributes);
    bench_agree("CURVE", 25519, &attributes);
}

static void bench_ed25519(void)
{
    psa_key_attributes_t attributes = PSA_KEY_ATTRIBUTES_INIT;
    psa_key_id_t         key = 0;
    psa_status_t         status;

    if (!bench_wanted("ED")) {
        return;
    }
    psa_set_key_type(&attributes,
        PSA_KEY_TYPE_ECC_KEY_PAIR(PSA_ECC_FAMILY_TWISTED_EDWARDS));
    psa_set_key_bits(&attributes, 255u);
    psa_set_key_usage_flags(&attributes,
        PSA_KEY_USAGE_SIGN_MESSAGE | PSA_KEY_USAGE_VERIFY_MESSAGE);
    psa_set_key_algorithm(&attributes, PSA_ALG_PURE_EDDSA);

    status = psa_generate_key(&attributes, &key);
    if (!bench_ok(status, "ED 25519")) {
        return;
    }
    (void)psa_destroy_key(key);

    bench_keygen("ED", 25519, &attributes);
    status = psa_generate_key(&attributes, &key);
    if (bench_ok(status, "ED 25519")) {
        bench_sign("ED", 25519, key, PSA_ALG_PURE_EDDSA, 32u, 1);
    }
    (void)psa_destroy_key(key);
}

/* ----- Post-quantum ------------------------------------------------------- */

#ifdef PSA_ALG_ML_KEM

static psa_status_t encapsulate_and_destroy(psa_key_id_t key, size_t *length)
{
    psa_key_attributes_t attributes = PSA_KEY_ATTRIBUTES_INIT;
    psa_key_id_t         secret = 0;
    psa_status_t         status;

    psa_set_key_type(&attributes, PSA_KEY_TYPE_DERIVE);
    psa_set_key_usage_flags(&attributes, PSA_KEY_USAGE_EXPORT);
    psa_set_key_algorithm(&attributes, PSA_ALG_HKDF(PSA_ALG_SHA_256));
    status = psa_encapsulate(key, PSA_ALG_ML_KEM, &attributes, &secret,
                             bench_ct, sizeof(bench_ct), length);
    if (status == PSA_SUCCESS) {
        status = psa_destroy_key(secret);
    }
    return status;
}

static psa_status_t decapsulate_and_destroy(psa_key_id_t key, size_t length)
{
    psa_key_attributes_t attributes = PSA_KEY_ATTRIBUTES_INIT;
    psa_key_id_t         secret = 0;
    psa_status_t         status;

    psa_set_key_type(&attributes, PSA_KEY_TYPE_DERIVE);
    psa_set_key_usage_flags(&attributes, PSA_KEY_USAGE_EXPORT);
    psa_set_key_algorithm(&attributes, PSA_ALG_HKDF(PSA_ALG_SHA_256));
    status = psa_decapsulate(key, PSA_ALG_ML_KEM, bench_ct, length,
                             &attributes, &secret);
    if (status == PSA_SUCCESS) {
        status = psa_destroy_key(secret);
    }
    return status;
}

/* algo is the name as the wolfCrypt benchmark has it, "ML-KEM 512 " */
static void bench_mlkem(const char *algo, size_t bits, int strength)
{
    psa_key_attributes_t attributes = PSA_KEY_ATTRIBUTES_INIT;
    psa_key_id_t         key = 0;
    psa_key_id_t         pub = 0;
    psa_status_t         status;
    size_t               length = 0;
    uint32_t             count;
    double               seconds;

    if (!bench_wanted(algo)) {
        return;
    }
    psa_set_key_type(&attributes, PSA_KEY_TYPE_ML_KEM_KEY_PAIR);
    psa_set_key_bits(&attributes, bits);
    psa_set_key_usage_flags(&attributes,
        PSA_KEY_USAGE_ENCRYPT | PSA_KEY_USAGE_DECRYPT);
    psa_set_key_algorithm(&attributes, PSA_ALG_ML_KEM);

    status = psa_generate_key(&attributes, &key);
    if (!bench_ok(status, algo)) {
        return;
    }
    bench_keygen(algo, strength, &attributes);

    status = import_public(key, PSA_KEY_USAGE_ENCRYPT, PSA_ALG_ML_KEM, &pub);
    if (status == PSA_SUCCESS) {
        BENCH_LOOP(1u, encapsulate_and_destroy(pub, &length));
    }
    (void)psa_destroy_key(pub);
    if (bench_ok(status, algo)) {
        show_ops(algo, strength, "encap", count, seconds);
        BENCH_LOOP(1u, decapsulate_and_destroy(key, length));
        if (bench_ok(status, algo)) {
            show_ops(algo, strength, "decap", count, seconds);
        }
    }
    (void)psa_destroy_key(key);
}

#endif /* PSA_ALG_ML_KEM */

#ifdef PSA_ALG_ML_DSA

/* The PSA key size of ML-DSA is its security strength in bits */
static void bench_mldsa(int parameters, size_t bits)
{
    psa_key_attributes_t attributes = PSA_KEY_ATTRIBUTES_INIT;
    psa_key_id_t         key = 0;
    psa_status_t         status;
    char                 name[16];

    if (!bench_wanted("ML-DSA")) {
        return;
    }
    psa_set_key_type(&attributes, PSA_KEY_TYPE_ML_DSA_KEY_PAIR);
    psa_set_key_bits(&attributes, bits);
    psa_set_key_usage_flags(&attributes,
        PSA_KEY_USAGE_SIGN_MESSAGE | PSA_KEY_USAGE_VERIFY_MESSAGE);
    psa_set_key_algorithm(&attributes, PSA_ALG_ML_DSA);

    (void)snprintf(name, sizeof(name), "ML-DSA %d", parameters);
    status = psa_generate_key(&attributes, &key);
    if (!bench_ok(status, name)) {
        return;
    }
    bench_keygen("ML-DSA", parameters, &attributes);
    bench_sign("ML-DSA", parameters, key, PSA_ALG_ML_DSA, 32u, 1);
    (void)psa_destroy_key(key);
}

#endif /* PSA_ALG_ML_DSA */

/* ----- The run ------------------------------------------------------------ */

void psa_bench_run(void)
{
    size_t i;

    for (i = 0; i < sizeof(bench_in); i++) {
        bench_in[i] = (uint8_t)i;
    }

    bench_self_test();
    bench_rng();

    bench_cipher("AES-128-CBC-enc", PSA_ALG_CBC_NO_PADDING, 128u, 0);
    bench_cipher("AES-128-CBC-dec", PSA_ALG_CBC_NO_PADDING, 128u, 1);
    bench_cipher("AES-256-CBC-enc", PSA_ALG_CBC_NO_PADDING, 256u, 0);
    bench_cipher("AES-256-CBC-dec", PSA_ALG_CBC_NO_PADDING, 256u, 1);
    bench_aead("AES-128-GCM-enc", PSA_KEY_TYPE_AES, PSA_ALG_GCM, 128u, 0);
    bench_aead("AES-128-GCM-dec", PSA_KEY_TYPE_AES, PSA_ALG_GCM, 128u, 1);
    bench_aead("AES-256-GCM-enc", PSA_KEY_TYPE_AES, PSA_ALG_GCM, 256u, 0);
    bench_aead("AES-256-GCM-dec", PSA_KEY_TYPE_AES, PSA_ALG_GCM, 256u, 1);
    bench_cipher("AES-128-CTR", PSA_ALG_CTR, 128u, 0);
    bench_cipher("AES-256-CTR", PSA_ALG_CTR, 256u, 0);
    bench_aead("AES-CCM-enc", PSA_KEY_TYPE_AES, PSA_ALG_CCM, 128u, 0);
    bench_aead("AES-CCM-dec", PSA_KEY_TYPE_AES, PSA_ALG_CCM, 128u, 1);
    bench_aead("CHA-POLY", PSA_KEY_TYPE_CHACHA20, PSA_ALG_CHACHA20_POLY1305,
               256u, 0);

    bench_hash_alg("SHA-256", PSA_ALG_SHA_256);
    bench_hash_alg("SHA-384", PSA_ALG_SHA_384);
    bench_hash_alg("SHA-512", PSA_ALG_SHA_512);
    bench_hash_alg("SHA3-256", PSA_ALG_SHA3_256);
    bench_hash_alg("SHA3-384", PSA_ALG_SHA3_384);
    bench_hash_alg("SHA3-512", PSA_ALG_SHA3_512);

    bench_mac("AES-128-CMAC", PSA_KEY_TYPE_AES, PSA_ALG_CMAC, 128u);
    bench_mac("AES-256-CMAC", PSA_KEY_TYPE_AES, PSA_ALG_CMAC, 256u);
    bench_mac("HMAC-SHA256", PSA_KEY_TYPE_HMAC, PSA_ALG_HMAC(PSA_ALG_SHA_256),
              256u);
    bench_mac("HMAC-SHA384", PSA_KEY_TYPE_HMAC, PSA_ALG_HMAC(PSA_ALG_SHA_384),
              384u);
    bench_mac("HMAC-SHA512", PSA_KEY_TYPE_HMAC, PSA_ALG_HMAC(PSA_ALG_SHA_512),
              512u);

    bench_rsa();
    bench_ecc("SECP256R1", 256u, PSA_ALG_SHA_256, 32u);
    bench_ecc("SECP384R1", 384u, PSA_ALG_SHA_384, 48u);
    bench_curve25519();
    bench_ed25519();

#ifdef PSA_ALG_ML_KEM
    bench_mlkem("ML-KEM 512 ", 512u, 128);
    bench_mlkem("ML-KEM 768 ", 768u, 192);
    bench_mlkem("ML-KEM 1024", 1024u, 256);
#else
    bench_missing("ML-KEM 512");
    bench_missing("ML-KEM 768");
    bench_missing("ML-KEM 1024");
#endif
#ifdef PSA_ALG_ML_DSA
    bench_mldsa(44, 128u);
    bench_mldsa(65, 192u);
    bench_mldsa(87, 256u);
#else
    bench_missing("ML-DSA 44");
    bench_missing("ML-DSA 65");
    bench_missing("ML-DSA 87");
#endif
}
