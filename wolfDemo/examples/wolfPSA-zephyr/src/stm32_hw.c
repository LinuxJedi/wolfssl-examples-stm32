/* stm32_hw.c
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

/* The clocks of the STM32 AES and HASH, for wolfCrypt's STM32 port in the
 * wolfpsa-hw build. The STM32Cube HAL calls these when wolfCrypt starts and
 * stops a peripheral. */

#include <soc.h>

void HAL_CRYP_MspInit(CRYP_HandleTypeDef *hcryp)
{
    (void)hcryp;
    __HAL_RCC_AES_CLK_ENABLE();
}

void HAL_CRYP_MspDeInit(CRYP_HandleTypeDef *hcryp)
{
    (void)hcryp;
    __HAL_RCC_AES_CLK_DISABLE();
}

void HAL_HASH_MspInit(HASH_HandleTypeDef *hhash)
{
    (void)hhash;
    __HAL_RCC_HASH_CLK_ENABLE();
}

void HAL_HASH_MspDeInit(HASH_HandleTypeDef *hhash)
{
    (void)hhash;
    __HAL_RCC_HASH_CLK_DISABLE();
}
