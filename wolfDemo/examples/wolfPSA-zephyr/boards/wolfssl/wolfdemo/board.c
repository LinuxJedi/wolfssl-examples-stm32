/* board.c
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

#include <zephyr/platform/hooks.h>
#include <soc.h>

/* Turns the flash prefetch on, as ST's HAL does and Zephyr does not. Code
 * that does not fit in the 8 KB instruction cache, an unrolled hash for one,
 * is up to a quarter faster with it. */
void board_early_init_hook(void)
{
    SET_BIT(FLASH->ACR, FLASH_ACR_PRFTEN);
}
