/* bench.h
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

/* What the parts of the wolfDemo PSA Crypto benchmark share */

#ifndef WOLFDEMO_BENCH_H
#define WOLFDEMO_BENCH_H

/* ----- psa_bench.c: the benchmark, which is PSA Crypto API calls only ----- */

/* Runs every benchmark once and prints a line for each result */
void psa_bench_run(void);

/* What psa_bench.c needs from the platform, in main.c */

/* Seconds since some point in the past */
double bench_now(void);

/* A result has been printed: the time is not being measured */
void bench_result_shown(void);

/* 0 to leave out the results with this name, or that start with it */
int bench_wanted(const char *name);

/* ----- provider_*.c: the PSA Crypto provider of this build ---------------- */

const char *provider_name(void);     /* "wolfPSA" */
const char *provider_version(void);  /* "5.9.4" */
const char *provider_detail(void);   /* what it is built on or with */

/* ----- leds.c: the bark bars ---------------------------------------------- */

int  leds_init(void);
void leds_bark(void);       /* one bark, about a third of a second */
void leds_fade_run(void);   /* LED only demo, never returns */

/* ----- builds.c: the builds that take turns (CONFIG_BENCH_MULTI) ---------- */

unsigned long builds_run(void);   /* the number of the run that starts */
void          builds_next(void);  /* reset into the next build */

#endif /* WOLFDEMO_BENCH_H */
