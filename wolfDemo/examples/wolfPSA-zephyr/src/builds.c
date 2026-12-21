/* builds.c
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
 * The builds of "make".
 *
 * An image has one PSA Crypto provider: Mbed TLS and wolfPSA both define
 * the psa_*() functions. So comparing them on one board takes a build of
 * the benchmark for each, CONFIG_BENCH_BUILDS of them, linked
 * CONFIG_BENCH_BUILD_SIZE bytes apart in the flash. A build runs the
 * benchmark once, notes which build is next and resets the MCU, so every
 * build starts from the same state.
 *
 * A reset always starts the build at the start of the flash. Before it does
 * anything else it looks at the note and jumps to the reset handler of the
 * build that is to run. The note is in RAM that Zephyr does not use (the
 * "kept" node in app.overlay). A reset does not clear RAM, but power on
 * does: then the note is not valid and the first build runs.
 */

#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/devicetree.h>
#include <zephyr/sys/reboot.h>

#include "bench.h"

#define KEPT_MAGIC 0x57505A31u  /* "WPZ1" */

typedef struct {
    uint32_t magic;
    uint32_t size;      /* of this, so a new firmware starts again */
    uint32_t next;      /* the build to run after a reset */
    uint32_t next_inv;  /* ~next */
    uint32_t runs;      /* benchmark runs so far, by all the builds */
} kept_t;

BUILD_ASSERT(sizeof(kept_t) <= DT_REG_SIZE(DT_NODELABEL(kept)));

#define KEPT ((kept_t *)DT_REG_ADDR(DT_NODELABEL(kept)))

static int kept_valid(void)
{
    return KEPT->magic == KEPT_MAGIC && KEPT->size == sizeof(kept_t) &&
        KEPT->next < CONFIG_BENCH_BUILDS && KEPT->next_inv == ~KEPT->next;
}

static void kept_set_next(uint32_t next)
{
    KEPT->next     = next;
    KEPT->next_inv = ~next;
}

static void kept_check(void)
{
    if (!kept_valid()) {
        memset(KEPT, 0, sizeof(kept_t));
        KEPT->magic = KEPT_MAGIC;
        KEPT->size  = sizeof(kept_t);
        kept_set_next(CONFIG_BENCH_BUILD);
    }
}

/* Called from Zephyr's reset handler (CONFIG_SOC_RESET_HOOK), before .data
 * and .bss are set up: nothing here may use them */
void soc_reset_hook(void)
{
    const uint32_t *vectors;
    uint32_t        entry;

    if (!kept_valid() || KEPT->next == CONFIG_BENCH_BUILD) {
        return;
    }

    /* The vector table of the build: its stack pointer, then its reset
     * handler, which is Thumb code in its part of the flash. If there is
     * no build there this one runs instead. */
    vectors = (const uint32_t *)(DT_REG_ADDR(DT_CHOSEN(zephyr_flash)) +
        KEPT->next * (uint32_t)CONFIG_BENCH_BUILD_SIZE);
    entry = vectors[1];
    if ((entry & 1u) == 0 || entry < (uint32_t)vectors ||
            entry >= (uint32_t)vectors + (uint32_t)CONFIG_BENCH_BUILD_SIZE) {
        return;
    }

    /* It sets its own vector table and stacks */
    __asm__ volatile("msr msp, %0\n"
                     "bx  %1\n" : : "r" (vectors[0]), "r" (entry));
    CODE_UNREACHABLE;
}

unsigned long builds_run(void)
{
    kept_check();
    /* A reset part way through the run starts this build again */
    kept_set_next(CONFIG_BENCH_BUILD);
    return ++KEPT->runs;
}

void builds_next(void)
{
    kept_check();
    kept_set_next((CONFIG_BENCH_BUILD + 1u) % CONFIG_BENCH_BUILDS);
    sys_reboot(SYS_REBOOT_COLD);
    CODE_UNREACHABLE;
}
