/**
 * @file gestures.cpp
 * @brief Turns raw touch input into taps and holds.
 *
 * Copyright 2026 Markus Propach
 * SPDX-License-Identifier: Apache-2.0
 */
#include "gestures.h"

#include <Arduino.h>

#include "config.h"
#include "logger.h"
#include "touch.h"

namespace {

constexpr const char *TAG = "gesture";
constexpr uint32_t DEBOUNCE_MS = 30;

bool lastRaw = false;
bool pressed = false;        /* debounced touch state */
bool pressing = false;       /* current touch may still become a tap */
bool holding = false;        /* current touch has become a hold */
uint32_t lastRawChange = 0;
uint32_t pressStart = 0;
uint32_t lastTapEnd = 0;
uint8_t tapCount = 0;

}  /* namespace */

namespace gestures {

Gesture update()
{
    const uint32_t now = millis();

    bool raw = touch::isTouched();
    if (raw != lastRaw) {
        lastRaw = raw;
        lastRawChange = now;
    }

    bool changed = false;
    if (now - lastRawChange > DEBOUNCE_MS && raw != pressed) {
        pressed = raw;
        changed = true;
    }

    if (changed && pressed) {
        pressing = true;
        pressStart = now;
        if (tapCount > 0)
            LOG_D(TAG, "pause %lu ms", (unsigned long)(now - lastTapEnd));
    }

    if (pressed && pressing && !holding && now - pressStart > HOLD_MS) {
        holding = true;
        uint8_t taps = tapCount;
        tapCount = 0;
        LOG_I(TAG, "hold (after %u tap(s))", taps);
        return { Event::HoldStart, taps };
    }

    if (changed && !pressed) {
        LOG_D(TAG, "touch %lu ms", (unsigned long)(now - pressStart));
        bool wasHolding = holding;
        bool wasPressing = pressing;
        holding = false;
        pressing = false;
        if (wasHolding)
            return { Event::HoldEnd, 0 };
        if (wasPressing) {
            tapCount++;
            lastTapEnd = now;
        }
    }

    if (!pressing && tapCount > 0 && now - lastTapEnd >= MULTI_TAP_MS) {
        uint8_t taps = tapCount;
        tapCount = 0;
        LOG_I(TAG, "%u tap(s)", taps);
        return { Event::Taps, taps };
    }

    return { Event::None, 0 };
}

}  /* namespace gestures */
