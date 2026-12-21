/**
 * @file gestures.h
 * @brief Turns raw touch input into taps and holds.
 *
 * Copyright 2026 Markus Propach
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#include <stdint.h>

namespace gestures {

/** @brief Kind of gesture that was recognised. */
enum class Event : uint8_t {
    None,       /**< Nothing happened. */
    Taps,       /**< A sequence of short taps has ended. */
    HoldStart,  /**< The touch has lasted longer than HOLD_MS. */
    HoldEnd,    /**< The finger was lifted after a hold. */
};

/** @brief A recognised gesture. */
struct Gesture {
    Event event;    /**< What happened. */
    uint8_t count;  /**< Taps: number of taps. HoldStart: taps right before the hold. Otherwise 0. */
    uint32_t time;  /**< HoldEnd: when the finger was lifted, in ms (millis()). Otherwise 0. */
};

/**
 * @brief Read the touch sensor and recognise gestures.
 *
 * Call this from loop(). A tap sequence is reported MULTI_TAP_MS after the
 * last tap, so that double and triple taps can be told apart.
 *
 * @return The recognised gesture, or Event::None. At most one per call.
 */
Gesture update();

}  /* namespace gestures */
