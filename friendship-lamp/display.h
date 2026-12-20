/**
 * @file display.h
 * @brief What the LEDs show: base light, short effects and status signals.
 *
 * Copyright 2026 Markus Propach
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#include <stdint.h>

namespace display {

/** @brief Short animations shown over the base light. */
enum class Effect : uint8_t {
    None,            /**< No effect. */
    Delivered,       /**< Short flash in the sent colour. */
    NotDelivered,    /**< Two red flashes. */
    PartnerOnline,   /**< Rainbow spiral. */
    PartnerOffline,  /**< Gentle good bye: breathing, collapsing to the middle, glowing out. */
};

/** @brief Connection status, shown instead of the base light when not Ok. */
enum class Status : uint8_t {
    Ok,              /**< Everything fine, show the base light. */
    SetupPortal,     /**< Pulsing purple: setup hotspot active. */
    Offline,         /**< Pulsing orange: no Wi-Fi or broker unreachable. */
    Error,           /**< Pulsing red: credentials or certificate rejected. */
};

/**
 * @brief Set the base light the lamp fades to.
 * @param on true to light up, false to fade to dark.
 * @param hue Hue of the base light, 0..65535. Ignored while off.
 */
void setBase(bool on, uint16_t hue);

/**
 * @brief Show the base light immediately instead of fading to it.
 */
void jumpToBase();

/**
 * @brief Start a short effect. A running effect is replaced.
 * @param effect Effect to play.
 * @param hue Colour of the effect, used by Effect::Delivered only.
 */
void play(Effect effect, uint16_t hue = 0);

/**
 * @brief Draw the next frame.
 *
 * Call this from loop(); it draws at most 50 frames per second. Priority:
 * colour wheel, then effects, then status, then base light. Night dimming is
 * applied to everything.
 *
 * @param status Current connection status.
 * @param cycling true while the user holds the plate to pick a colour.
 * @param cycleHue Hue to show while cycling, 0..65535.
 */
void render(Status status, bool cycling, uint16_t cycleHue);

}  /* namespace display */
