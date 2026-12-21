/**
 * @file leds.cpp
 * @brief LED frame buffer with current limiting and dimming.
 *
 * Copyright 2026 Markus Propach
 * SPDX-License-Identifier: Apache-2.0
 */
#include "leds.h"

#include <Adafruit_NeoPixel.h>
#include <string.h>

#include "config.h"

namespace {

/* Rough power model of a WS2812B strip and the controller. */
constexpr float MA_PER_CHANNEL   = 20.0f;  /* one colour channel at full brightness */
constexpr float MA_IDLE_PER_LED  = 1.0f;
constexpr float MA_CONTROLLER    = 80.0f;  /* ESP8266 on average */
constexpr float MIN_LED_BUDGET   = 20.0f;

Adafruit_NeoPixel strip(LED_COUNT, LED_PIN, NEO_GRB + NEO_KHZ800);
uint8_t frame[LED_COUNT][3];
float dimming = 1.0f;

/**
 * @brief Check a pixel index.
 * @param index Pixel index.
 * @return true if 0 <= index < LED_COUNT.
 */
bool inRange(int index) { return index >= 0 && index < LED_COUNT; }

}  /* namespace */

namespace leds {

uint32_t hueToRgb(uint16_t hue)
{
    return Adafruit_NeoPixel::gamma32(Adafruit_NeoPixel::ColorHSV(hue, 255, 255));
}

void begin()
{
    strip.begin();
    clear();
    show();
}

void clear()
{
    memset(frame, 0, sizeof(frame));
}

void set(int index, uint8_t r, uint8_t g, uint8_t b)
{
    if (!inRange(index))
        return;
    frame[index][0] = r;
    frame[index][1] = g;
    frame[index][2] = b;
}

void fill(uint8_t r, uint8_t g, uint8_t b)
{
    for (int i = 0; i < LED_COUNT; i++)
        set(i, r, g, b);
}

void fillHue(uint16_t hue)
{
    uint32_t c = hueToRgb(hue);
    fill(red(c), green(c), blue(c));
}

void blend(int index, uint8_t r, uint8_t g, uint8_t b, float alpha)
{
    if (!inRange(index))
        return;
    if (alpha < 0.0f)
        alpha = 0.0f;
    if (alpha > 1.0f)
        alpha = 1.0f;
    const uint8_t target[3] = { r, g, b };
    for (int ch = 0; ch < 3; ch++)
        frame[index][ch] = frame[index][ch] + (target[ch] - frame[index][ch]) * alpha;
}

void setDimming(float factor)
{
    dimming = factor;
}

void show()
{
    uint32_t sum = 0;
    for (int i = 0; i < LED_COUNT; i++)
        sum += frame[i][0] + frame[i][1] + frame[i][2];

    float budget = MAX_MILLIAMPS - MA_CONTROLLER - LED_COUNT * MA_IDLE_PER_LED;
    if (budget < MIN_LED_BUDGET)
        budget = MIN_LED_BUDGET;
    /* Brightness the strip gets before the current limit: dimming and MAX_BRIGHTNESS. */
    float brightness = dimming * MAX_BRIGHTNESS / 255.0f;
    float needed = sum * (MA_PER_CHANNEL / 255.0f) * brightness;

    float scale = (needed > budget) ? budget / needed : 1.0f;
    scale *= brightness;

    for (int i = 0; i < LED_COUNT; i++) {
        /* The frame buffer runs bottom to top; map it to the physical strip. */
        int pixel = LED_STRIP_REVERSED ? LED_COUNT - 1 - i : i;
        strip.setPixelColor(pixel, frame[i][0] * scale, frame[i][1] * scale, frame[i][2] * scale);
    }
    strip.show();
}

}  /* namespace leds */
