/* provider_mbedtls.c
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

/* PSA Crypto from Mbed TLS, which has it from TF-PSA-Crypto */

#include <mbedtls/build_info.h>
#include <tf-psa-crypto/build_info.h>

#include "bench.h"

const char *provider_name(void)
{
    return "Mbed TLS";
}

const char *provider_version(void)
{
    return MBEDTLS_VERSION_STRING;
}

const char *provider_detail(void)
{
    return "TF-PSA-Crypto " TF_PSA_CRYPTO_VERSION_STRING;
}
