/**
 * @file clock.h
 * @brief Wall clock via NTP, used for TLS certificate checks and night mode.
 *
 * Copyright 2026 Markus Propach
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

namespace clock_time {

/**
 * @brief Start NTP synchronisation in the time zone set by TIMEZONE.
 *
 * Synchronisation happens in the background once Wi-Fi is connected.
 */
void begin();

/**
 * @brief Log once when the clock has been set. Call this from loop().
 */
void loop();

/**
 * @brief Check whether the clock has been set.
 * @return true once a valid time was received via NTP.
 */
bool isValid();

/**
 * @brief Check whether it is night time.
 * @return true between NIGHT_START_HOUR and NIGHT_END_HOUR local time,
 *         false otherwise or while the clock is not set.
 */
bool isNight();

}  /* namespace clock_time */
