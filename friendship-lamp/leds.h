/**
 * @file leds.h
 * @brief LED frame buffer with current limiting and dimming.
 *
 * Drawing functions only change an internal frame buffer. Nothing becomes
 * visible until leds::show() is called.
 *
 * Copyright 2026 Markus Propach
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#include <stdint.h>

namespace leds {

/**
 * @brief Extract the red component of a packed colour.
 * @param c Colour in 0x00RRGGBB format.
 * @return Red component, 0..255.
 */
inline uint8_t red(uint32_t c) { return (c >> 16) & 0xFF; }

/**
 * @brief Extract the green component of a packed colour.
 * @param c Colour in 0x00RRGGBB format.
 * @return Green component, 0..255.
 */
inline uint8_t green(uint32_t c) { return (c >> 8) & 0xFF; }

/**
 * @brief Extract the blue component of a packed colour.
 * @param c Colour in 0x00RRGGBB format.
 * @return Blue component, 0..255.
 */
inline uint8_t blue(uint32_t c) { return c & 0xFF; }

/**
 * @brief Convert a hue into a fully saturated, gamma-corrected colour.
 * @param hue Hue on the colour wheel, 0..65535 (0 = red).
 * @return Colour in 0x00RRGGBB format.
 */
uint32_t hueToRgb(uint16_t hue);

/**
 * @brief Initialise the LED strip and switch all LEDs off.
 */
void begin();

/**
 * @brief Set all pixels in the frame buffer to black.
 */
void clear();

/**
 * @brief Set one pixel in the frame buffer.
 * Index 0 is the bottom of the lamp, regardless of how the strip is mounted
 * (see LED_STRIP_REVERSED).
 *
 * @param index Pixel index, 0..LED_COUNT-1. Out-of-range indices are ignored.
 * @param r Red component, 0..255.
 * @param g Green component, 0..255.
 * @param b Blue component, 0..255.
 */
void set(int index, uint8_t r, uint8_t g, uint8_t b);

/**
 * @brief Set all pixels in the frame buffer to the same colour.
 * @param r Red component, 0..255.
 * @param g Green component, 0..255.
 * @param b Blue component, 0..255.
 */
void fill(uint8_t r, uint8_t g, uint8_t b);

/**
 * @brief Set all pixels in the frame buffer to the colour of a hue.
 * @param hue Hue on the colour wheel, 0..65535.
 */
void fillHue(uint16_t hue);

/**
 * @brief Mix a colour over the pixel that is already in the frame buffer.
 * @param index Pixel index, 0..LED_COUNT-1. Out-of-range indices are ignored.
 * @param r Red component, 0..255.
 * @param g Green component, 0..255.
 * @param b Blue component, 0..255.
 * @param alpha Opacity of the new colour, 0 (invisible) .. 1 (replaces the pixel).
 */
void blend(int index, uint8_t r, uint8_t g, uint8_t b, float alpha);

/**
 * @brief Set a global dimming factor, e.g. for night mode.
 * @param factor Brightness factor, 0 (dark) .. 1 (full brightness).
 */
void setDimming(float factor);

/**
 * @brief Send the frame buffer to the LEDs.
 *
 * The brightness is reduced automatically so that the estimated current of
 * LEDs and controller stays below MAX_MILLIAMPS.
 */
void show();

}  /* namespace leds */
