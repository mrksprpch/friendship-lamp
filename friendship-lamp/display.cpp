/**
 * @file display.cpp
 * @brief What the LEDs show: base light, short effects and status signals.
 *
 * Copyright 2026 Markus Propach
 * SPDX-License-Identifier: Apache-2.0
 */
#include "display.h"

#include <Arduino.h>
#include <math.h>

#include "clock.h"
#include "config.h"
#include "leds.h"

namespace {

constexpr uint32_t FRAME_MS             = 20;     /* 50 frames per second */
constexpr float    NIGHT_FADE_PER_FRAME = 0.01f;  /* ~2 s to reach night brightness */
constexpr uint32_t STATUS_PULSE_MS      = 2000;

constexpr uint32_t DELIVERED_MS      = 600;
constexpr uint32_t NOT_DELIVERED_MS  = 800;
constexpr uint32_t NOT_DELIVERED_ON  = 200;
constexpr uint32_t ONLINE_MS         = 5000;
constexpr uint32_t ONLINE_FADE_IN    = 500;
constexpr uint32_t ONLINE_FADE_OUT   = 1000;
constexpr uint32_t ONLINE_TURNS      = 2;
constexpr uint32_t OFFLINE_MS        = 3000;
constexpr uint32_t OFFLINE_FADE_IN   = 300;
constexpr float    OFFLINE_START     = 400.0f;
constexpr float    OFFLINE_SPREAD    = 2200.0f;
constexpr float    OFFLINE_LED_FADE  = 400.0f;

bool baseOn = false;
uint16_t baseHue = 0;
float currentRgb[3] = { 0, 0, 0 };   /* displayed base colour, for smooth fading */
float nightFactor = 1.0f;

display::Effect effect = display::Effect::None;
uint32_t effectStart = 0;
uint16_t effectHue = 0;

/**
 * @brief Get the colour of the base light.
 * @param[out] rgb Red, green and blue component; all 0 while the base light is off.
 */
void baseTarget(float rgb[3])
{
    rgb[0] = rgb[1] = rgb[2] = 0.0f;
    if (baseOn) {
        uint32_t c = leds::hueToRgb(baseHue);
        rgb[0] = leds::red(c);
        rgb[1] = leds::green(c);
        rgb[2] = leds::blue(c);
    }
}

/**
 * @brief Smooth pulse for status animations.
 * @param periodMs Duration of one pulse in ms.
 * @return Brightness factor between 0.1 and 1.0.
 */
float pulse(uint32_t periodMs)
{
    float phase = (millis() % periodMs) / (float)periodMs;
    return 0.1f + 0.9f * (0.5f - 0.5f * cosf(phase * 2.0f * PI));
}

/**
 * @brief Fade the displayed base colour towards the target and draw it.
 *
 * Exponential fade; FADE_MS is roughly the time to get close to the target.
 */
void drawBase()
{
    static const float step = 1.0f - expf(-(float)FRAME_MS / (FADE_MS / 3.0f));
    float target[3];
    baseTarget(target);
    for (int ch = 0; ch < 3; ch++)
        currentRgb[ch] += (target[ch] - currentRgb[ch]) * step;
    leds::fill(currentRgb[0] + 0.5f, currentRgb[1] + 0.5f, currentRgb[2] + 0.5f);
}

/**
 * @brief Draw the "delivered" flash.
 *
 * Some white is added so the flash is visible over the same colour, unless
 * the lamp is dark.
 *
 * @param t Time since the effect started, in ms.
 */
void drawDelivered(uint32_t t)
{
    const uint32_t half = DELIVERED_MS / 2;
    float alpha = t < half ? t / (float)half : (DELIVERED_MS - t) / (float)half;
    uint32_t c = leds::hueToRgb(effectHue);

    /* Add some white so the flash is visible over the same colour, unless the lamp is off. */
    bool lampDark = currentRgb[0] + currentRgb[1] + currentRgb[2] < 30.0f;
    int boost = lampDark ? 0 : 90;
    uint8_t r = min(255, leds::red(c) + boost);
    uint8_t g = min(255, leds::green(c) + boost);
    uint8_t b = min(255, leds::blue(c) + boost);

    for (int i = 0; i < LED_COUNT; i++)
        leds::blend(i, r, g, b, alpha);
}

/**
 * @brief Draw the "not delivered" signal: two red flashes.
 * @param t Time since the effect started, in ms.
 */
void drawNotDelivered(uint32_t t)
{
    if ((t / NOT_DELIVERED_ON) % 2 == 0)
        leds::fill(255, 0, 0);
}

/**
 * @brief Draw the "partner online" rainbow spiral.
 * @param t Time since the effect started, in ms.
 */
void drawPartnerOnline(uint32_t t)
{
    float alpha = 1.0f;
    if (t < ONLINE_FADE_IN)
        alpha = t / (float)ONLINE_FADE_IN;
    if (t > ONLINE_MS - ONLINE_FADE_OUT)
        alpha = (ONLINE_MS - t) / (float)ONLINE_FADE_OUT;

    uint16_t start = (uint16_t)(t * 65536ULL * ONLINE_TURNS / ONLINE_MS);
    for (int i = 0; i < LED_COUNT; i++) {
        uint32_t c = leds::hueToRgb(start + (uint32_t)i * 65536UL / LED_COUNT);
        leds::blend(i, leds::red(c), leds::green(c), leds::blue(c), alpha);
    }
}

/**
 * @brief Draw the "partner offline" signal: blue light going out LED by LED.
 * @param t Time since the effect started, in ms.
 */
void drawPartnerOffline(uint32_t t)
{
    float fadeIn = t < OFFLINE_FADE_IN ? t / (float)OFFLINE_FADE_IN : 1.0f;
    for (int i = 0; i < LED_COUNT; i++) {
        /* LEDs go out one after another, from the last to the first. */
        float start = OFFLINE_START + (LED_COUNT - 1 - i) * (OFFLINE_SPREAD / LED_COUNT);
        float level = 1.0f;
        if (t > start)
            level = max(0.0f, 1.0f - (t - start) / OFFLINE_LED_FADE);
        leds::blend(i, 0, 30, 200, level * fadeIn);
    }
}

/**
 * @brief Draw the running effect over the base light.
 * @return false once the effect has ended, true otherwise.
 */
bool drawEffect()
{
    uint32_t t = millis() - effectStart;
    switch (effect) {
    case display::Effect::Delivered:
        if (t >= DELIVERED_MS)
            return false;
        drawDelivered(t);
        return true;
    case display::Effect::NotDelivered:
        if (t >= NOT_DELIVERED_MS)
            return false;
        drawNotDelivered(t);
        return true;
    case display::Effect::PartnerOnline:
        if (t >= ONLINE_MS)
            return false;
        drawPartnerOnline(t);
        return true;
    case display::Effect::PartnerOffline:
        if (t >= OFFLINE_MS)
            return false;
        drawPartnerOffline(t);
        return true;
    default:
        return false;
    }
}

/**
 * @brief Draw a pulsing status colour over the whole lamp.
 * @param status Status to show; Status::Ok draws nothing.
 */
void drawStatus(display::Status status)
{
    float level = pulse(STATUS_PULSE_MS) * STATUS_BRIGHTNESS;
    switch (status) {
    case display::Status::SetupPortal:
        leds::fill(0.6f * level, 0, level);
        break;
    case display::Status::Error:
        leds::fill(level, 0, 0);
        break;
    case display::Status::Offline:
        leds::fill(level, 0.27f * level, 0);
        break;
    default:
        break;
    }
}

}  /* namespace */

namespace display {

void setBase(bool on, uint16_t hue)
{
    baseOn = on;
    baseHue = hue;
}

void jumpToBase()
{
    baseTarget(currentRgb);
}

void play(Effect e, uint16_t hue)
{
    effect = e;
    effectStart = millis();
    effectHue = hue;
}

void render(Status status, bool cycling, uint16_t cycleHue)
{
    static uint32_t lastFrame = 0;
    uint32_t now = millis();
    if (now - lastFrame < FRAME_MS)
        return;
    lastFrame = now;

    float nightTarget = clock_time::isNight() ? NIGHT_PERCENT / 100.0f : 1.0f;
    nightFactor += (nightTarget - nightFactor) * NIGHT_FADE_PER_FRAME;
    leds::setDimming(nightFactor);

    drawBase();

    /* Priority: colour wheel, then short effects, then status. */
    if (cycling) {
        leds::fillHue(cycleHue);
    } else if (effect != Effect::None && drawEffect()) {
        /* effect drawn */
    } else {
        effect = Effect::None;
        if (status != Status::Ok)
            drawStatus(status);
    }

    leds::show();
}

}  /* namespace display */
