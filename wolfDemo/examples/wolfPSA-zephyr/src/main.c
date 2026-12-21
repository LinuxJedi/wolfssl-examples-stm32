/* main.c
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
 * Runs the PSA Crypto benchmark on the wolfDemo board under Zephyr, in a
 * loop with a pause between runs. Output goes to USART1 (the USB-C port) and
 * each result makes the wolf bark on the LED bars. Hold BT2 during reset for
 * the LED only demo instead.
 *
 * "make" puts three builds of this in the flash: PSA Crypto from Mbed TLS,
 * from wolfPSA, and from wolfPSA with the STM32 AES and HASH. Each runs the benchmark once and
 * resets the MCU into the next one, see builds.c.
 */

#include <stdio.h>
#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/version.h>

#include <psa/crypto.h>

#include "bench.h"

#define MCU_NAME "STM32U585"

static const struct gpio_dt_spec bt2 = GPIO_DT_SPEC_GET(DT_ALIAS(sw1), gpios);

double bench_now(void)
{
    return (double)k_cycle_get_64() / (double)sys_clock_hw_cycles_per_sec();
}

/* The bark blocks, and the benchmark is not timing anything when it prints a
 * result, so it does not change the results */
void bench_result_shown(void)
{
    fflush(stdout);
    leds_bark();
}

/* CONFIG_BENCH_ONLY is the starts of the names to run, with commas between
 * them. Empty is all of them. */
int bench_wanted(const char *name)
{
    const char *only = CONFIG_BENCH_ONLY;
    size_t      length;

    if (only[0] == '\0') {
        return 1;
    }
    while (only[0] != '\0') {
        length = strcspn(only, ",");
        if (length > 0 && strncmp(name, only, length) == 0) {
            return 1;
        }
        only += length;
        only += strspn(only, ", ");
    }
    return 0;
}

static int bt2_pressed(void)
{
    if (!gpio_is_ready_dt(&bt2) ||
            gpio_pin_configure_dt(&bt2, GPIO_INPUT) != 0) {
        return 0;
    }
    return gpio_pin_get_dt(&bt2) > 0;
}

int main(void)
{
    unsigned long run = 0;
    psa_status_t  status;

    (void)leds_init();
    if (bt2_pressed()) {
        leds_fade_run();
    }

    status = psa_crypto_init();

    while (1) {
#ifdef CONFIG_BENCH_MULTI
        run = builds_run();
#else
        run++;
#endif

        /* Clear the terminal and print the banner. ../bench_dash.py reads
         * these lines too. */
        printf("\x1b[2J\x1b[H");
        printf("\x1b[4m\x1b[97mwolf\x1b[96mSSL \x1b[38;2;255;210;0m"
               MCU_NAME " @ %u MHz, PSA Crypto on Zephyr "
               KERNEL_VERSION_STRING "\x1b[0m\n",
               (unsigned int)(sys_clock_hw_cycles_per_sec() / 1000000u));
        printf("%s %s (%s), benchmark run %lu\n", provider_name(),
               provider_version(), provider_detail(), run);
#ifdef CONFIG_BENCH_MULTI
        printf("Build %d of %d: " CONFIG_BENCH_BUILD_NAMES "\n",
               CONFIG_BENCH_BUILD + 1, CONFIG_BENCH_BUILDS);
#endif

        if (status == PSA_SUCCESS) {
            psa_bench_run();
        }
        else {
            printf("psa_crypto_init() failed, PSA status %d\n", (int)status);
        }
        printf("Benchmark complete\n");
        fflush(stdout);

        k_msleep(CONFIG_BENCH_RUN_DELAY_MS);

#ifdef CONFIG_BENCH_MULTI
        builds_next();
#endif
    }
    return 0;
}
