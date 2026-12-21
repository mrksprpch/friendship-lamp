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
 * @return true if the MPR121 was found, false otherwise. isTouched() then
 *         keeps looking for it.
 */
bool begin();

/**
 * @brief Get the current touch state.
 *
 * The sensor is read at most every 10 ms; calls in between return the last
 * state. If the sensor was reset (e.g. by a static discharge) or was
 * disconnected, it is restarted from here with its previous calibration, which
 * takes about 0.15 s.
 *
 * @return true while the plate is touched.
 */
bool isTouched();

}  /* namespace touch */
