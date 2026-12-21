/* user_settings.h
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
 * wolfCrypt for the wolfPSA build of the wolfDemo PSA Crypto benchmark
 * (CONFIG_WOLFSSL_SETTINGS_FILE). wolfPSA offers through the PSA Crypto API
 * what is turned on here.
 *
 * It is set up for speed: wolfCrypt's Thumb-2 assembly for the symmetric
 * algorithms, Curve25519 and ML-KEM, and its Cortex-M assembly for the RSA
 * and ECC math. CMakeLists.txt adds the assembly sources. The wolfpsa-hw
 * build (CONFIG_BENCH_STM32_HW) adds the AES and HASH hardware of the STM32.
 */

#ifndef WOLFDEMO_USER_SETTINGS_H
#define WOLFDEMO_USER_SETTINGS_H

#ifdef __cplusplus
extern "C" {
#endif

/* Platform: Zephyr, with no files and no TLS */
#define WOLFSSL_GENERAL_ALIGNMENT 4
#define SIZEOF_LONG_LONG 8
#define WOLFSSL_IGNORE_FILE_WARN
#define NO_FILESYSTEM
#define NO_WRITEV
#define WOLFCRYPT_ONLY
#define NO_ASN_TIME
#define NO_WOLFSSL_SMALL_STACK
#ifndef CONFIG_MULTITHREADING
    #define SINGLE_THREADED
#endif

/* RNG: a Hash-DRBG, which wolfCrypt seeds from Zephyr's entropy driver (the
 * STM32 TRNG) */
#define HAVE_HASHDRBG
/* RNG is the STM32's name for its TRNG, not wolfCrypt's old name for WC_RNG */
#define NO_OLD_RNGNAME

#ifdef CONFIG_BENCH_STM32_HW
/* The wolfpsa-hw build: wolfCrypt's STM32 port, with the STM32Cube HAL that
 * Zephyr has. AES (ECB, CBC, CTR and GCM, no 192-bit keys) and SHA-256 run
 * on the hardware, and the assembly below is for everything else. The RNG
 * stays with Zephyr's entropy driver. The PKA is left off: wolfCrypt's
 * Cortex-M assembly is faster than it for RSA and for most of ECC on this
 * part. */
#define WOLFSSL_STM32U5
#define WOLFSSL_STM32_CUBEMX
#define STM32_HAL_V2
#define STM32_HAL_TIMEOUT 0xFF
#endif

/* Thumb-2 assembly: AES, SHA-256, SHA-384/512, SHA-3/SHAKE, GHASH, ChaCha20,
 * Poly1305, Curve25519/Ed25519 and ML-KEM */
#define WOLFSSL_ARMASM
#define WOLFSSL_ARMASM_THUMB2
#define WOLFSSL_ARMASM_INLINE
#define WOLFSSL_ARMASM_NO_HW_CRYPTO
#define WOLFSSL_ARMASM_NO_NEON
#define WOLFSSL_ARM_ARCH 7
#define WOLFSSL_ARMASM_AES_BLOCK_INLINE

/* Math: wolfSSL multi-precision plus single-precision code, in Cortex-M
 * assembly, for the common RSA and ECC key sizes */
#define WOLFSSL_SP_MATH_ALL
#define WOLFSSL_HAVE_SP_RSA
#define WOLFSSL_HAVE_SP_ECC
#define WOLFSSL_SP_384
#define SP_WORD_SIZE 32
#define WOLFSSL_SP_ASM
#define WOLFSSL_SP_ARM_CORTEX_M_ASM

/* RSA */
#define WC_RSA_BLINDING
#define WC_RSA_PSS
#define WOLFSSL_KEY_GEN
#define TFM_TIMING_RESISTANT

/* ECC. PSA signs any hash, an all zero one too. */
#define HAVE_ECC
#define ECC_USER_CURVES
#define HAVE_ECC384
#define HAVE_ECC_KEY_EXPORT
#define HAVE_ECC_KEY_IMPORT
#define ECC_SHAMIR
#define ECC_TIMING_RESISTANT
#define WC_ALLOW_ECC_ZERO_HASH

/* Curve25519 / Ed25519 */
#define HAVE_CURVE25519
#define HAVE_ED25519
#define WOLFSSL_ED25519_STREAMING_VERIFY

/* AES. wolfPSA is built with WOLFPSA_AES_FAST (wolfpsa.conf), which lets it
 * use the Thumb-2 AES and a GHASH table. */
#define HAVE_AESGCM
#define GCM_TABLE_4BIT
#define HAVE_AESCCM
#define HAVE_AES_ECB
#define WOLFSSL_AES_DIRECT
#define WOLFSSL_AES_COUNTER
#define WOLFSSL_CMAC

/* ChaCha20-Poly1305 */
#define HAVE_CHACHA
#define HAVE_POLY1305
#define HAVE_ONE_TIME_AUTH

/* Hashes */
#define WOLFSSL_SHA384
#define WOLFSSL_SHA512
#define WOLFSSL_SHA3
#define WOLFSSL_SHAKE128
#define WOLFSSL_SHAKE256
#define HAVE_HKDF

/* Post-quantum: ML-KEM and ML-DSA. The ML-KEM small memory options cut its
 * heap use to a third at no cost in speed on this part. */
#define WOLFSSL_HAVE_MLKEM
#define WOLFSSL_MLKEM_MAKEKEY_SMALL_MEM
#define WOLFSSL_MLKEM_ENCAPSULATE_SMALL_MEM
#define WOLFSSL_HAVE_MLDSA

/* Drop legacy / unused algorithms */
#define NO_MD4
#define NO_MD5
#define NO_SHA
#define NO_DSA
#define NO_DH
#define NO_RC4
#define NO_DES3
#define NO_PSK
#define NO_PWDBASED
#define NO_OLD_TLS

#ifdef __cplusplus
}
#endif

#endif /* WOLFDEMO_USER_SETTINGS_H */
