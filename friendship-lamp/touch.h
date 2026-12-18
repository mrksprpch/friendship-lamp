/**
 * @file touch.h
 * @brief Capacitive touch input via an MPR121 sensor.
 *
 * Copyright 2026 Markus Propach
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

namespace touch {

/**
 * @brief Initialise the MPR121 and calibrate the touch electrode.
 *
 * The sensor takes the current reading as "not touched", so the plate must
 * not be touched while this runs (about one second).
 *
 * @return true if the MPR121 was found, false otherwise. Without a sensor,
 *         isTouched() always returns false.
 */
bool begin();

/**
 * @brief Get the current touch state.
 *
 * The sensor is read at most every 10 ms; calls in between return the last
 * state.
 *
 * @return true while the plate is touched.
 */
bool isTouched();

}  /* namespace touch */
