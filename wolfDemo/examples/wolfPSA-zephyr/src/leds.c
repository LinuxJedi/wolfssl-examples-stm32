/* leds.c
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
 * wolfDemo LED "bark bars": led0 to led3 in the devicetree, from the
 * smallest bar (one LED) to the largest (four LEDs).
 *
 * leds_bark()     - one bark, a fade along the bars from the smallest to the
 *                   largest, after each benchmark result. It blocks until
 *                   the bark is over (~330 ms).
 * leds_fade_run() - LED only demo, a continuous cross-fade between the bars.
 *                   Never returns.
 *
 * Both are a software PWM that waits for the cycle counter, with no timer
 * interrupt of its own.
 */

#include <zephyr/kernel.h>
#include <zephyr/drivers/gpio.h>

#include "bench.h"

#define LED_COUNT 4
#define LED_NONE  0xFFu

static const struct gpio_dt_spec leds[LED_COUNT] = {
    GPIO_DT_SPEC_GET(DT_ALIAS(led0), gpios),
    GPIO_DT_SPEC_GET(DT_ALIAS(led1), gpios),
    GPIO_DT_SPEC_GET(DT_ALIAS(led2), gpios),
    GPIO_DT_SPEC_GET(DT_ALIAS(led3), gpios)
};

/* Software PWM: 64 brightness levels at ~1 kHz needs a ~64 kHz tick, one
 * every 16 us (62.5 kHz) */
#define PWM_LEVELS        64u
#define PWM_TICK_US       16u
#define BRIGHT_MAX        (PWM_LEVELS - 1u)
/* Brightness changes every N PWM periods (~1 ms each). Each fade from one bar
 * to the next takes PWM_LEVELS steps, so a demo cross-fade takes ~130 ms. A
 * bark is five fades (bar 0 up, three cross-fades, bar 3 down), ~330 ms. */
#define FADE_STEP_PERIODS 2u
#define BARK_STEP_PERIODS 1u

static int      leds_ready;
static int      demo;               /* cross-fade forever, not one bark */
static int      running;
static uint8_t  step_periods;
static uint8_t  pwm_phase;
static uint16_t period_acc;
static uint8_t  lead_led;           /* fading up, or LED_NONE */
static uint8_t  trail_led;          /* fading down, or LED_NONE */
static uint8_t  cross;              /* 0..BRIGHT_MAX */
static uint8_t  bright[LED_COUNT];
static uint8_t  lit;                /* the bars that are on, a bit each */

int leds_init(void)
{
    int i;

    for (i = 0; i < LED_COUNT; i++) {
        if (!gpio_is_ready_dt(&leds[i]) ||
                gpio_pin_configure_dt(&leds[i], GPIO_OUTPUT_INACTIVE) != 0) {
            return -1;
        }
    }
    leds_ready = 1;
    return 0;
}

/* Cross-fade one step: the trailing bar fades down while the leading bar
 * fades up. Once the leading bar is at full brightness it becomes the
 * trailing bar and the next bar starts to fade up. The demo wraps around
 * from the largest bar to the smallest, a bark ends once the largest bar has
 * faded out. */
static void fade_step(void)
{
    uint8_t i;

    for (i = 0; i < LED_COUNT; i++) {
        bright[i] = 0;
    }
    if (lead_led != LED_NONE) {
        bright[lead_led] = cross;
    }
    if (trail_led != LED_NONE) {
        bright[trail_led] = (uint8_t)(BRIGHT_MAX - cross);
    }

    if (cross < BRIGHT_MAX) {
        cross++;
        return;
    }

    cross = 0;
    trail_led = lead_led;
    if (demo) {
        lead_led = (uint8_t)((lead_led + 1) % LED_COUNT);
    }
    else if (lead_led == LED_NONE) {
        running = 0;
    }
    else if (lead_led + 1 < LED_COUNT) {
        lead_led++;
    }
    else {
        /* The largest bar fades out with nothing after it */
        lead_led = LED_NONE;
    }
}

/* Only the bars that change are written */
static void leds_set(uint8_t on)
{
    uint8_t changed = on ^ lit;
    uint8_t i;

    for (i = 0; i < LED_COUNT; i++) {
        if (changed & (1u << i)) {
            (void)gpio_pin_set_dt(&leds[i], (on >> i) & 1u);
        }
    }
    lit = on;
}

static void pwm_tick(void)
{
    uint8_t p = pwm_phase;
    uint8_t on = 0;
    uint8_t i;

    for (i = 0; i < LED_COUNT; i++) {
        if (bright[i] > p) {
            on |= (uint8_t)(1u << i);
        }
    }
    leds_set(on);

    p++;
    if (p >= PWM_LEVELS) {
        p = 0;
        if (++period_acc >= step_periods) {
            period_acc = 0;
            fade_step();
        }
    }
    pwm_phase = p;
}

/* Run the software PWM, a tick every PWM_TICK_US, until the fade ends. Then
 * turn all of the bars off. */
static void pwm_run(void)
{
    uint32_t tick = k_us_to_cyc_ceil32(PWM_TICK_US);
    uint32_t next = k_cycle_get_32();

    pwm_phase  = 0;
    period_acc = 0;
    running    = 1;

    while (running) {
        next += tick;
        while ((int32_t)(k_cycle_get_32() - next) < 0) {
        }
        pwm_tick();
    }

    leds_set(0);
}

void leds_bark(void)
{
    uint8_t i;

    if (!leds_ready) {
        return;
    }

    /* Start with the smallest bar fading up and nothing fading down */
    for (i = 0; i < LED_COUNT; i++) {
        bright[i] = 0;
    }
    lead_led     = 0;
    trail_led    = LED_NONE;
    cross        = 0;
    step_periods = BARK_STEP_PERIODS;
    demo         = 0;
    pwm_run();
}

void leds_fade_run(void)
{
    if (leds_ready) {
        /* Start with bar 3 fading down and bar 0 fading up */
        lead_led     = 0;
        trail_led    = LED_COUNT - 1;
        cross        = 0;
        step_periods = FADE_STEP_PERIODS;
        demo         = 1;
        fade_step();
        pwm_run();
    }

    while (1) {
        k_sleep(K_FOREVER);
    }
}
