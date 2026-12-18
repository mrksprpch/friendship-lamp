/**
 * @file clock.cpp
 * @brief Wall clock via NTP, used for TLS certificate checks and night mode.
 *
 * Copyright 2026 Markus Propach
 * SPDX-License-Identifier: Apache-2.0
 */
#include "clock.h"

#include <Arduino.h>
#include <time.h>

#include "config.h"

namespace {

/* Any time before this means the clock has not been set yet (Nov 2023). */
constexpr time_t EARLIEST_VALID_TIME = 1700000000;

}  /* namespace */

namespace clock_time {

void begin()
{
    configTime(TIMEZONE, NTP_SERVER_1, NTP_SERVER_2);
}

bool isValid()
{
    return time(nullptr) > EARLIEST_VALID_TIME;
}

bool isNight()
{
    if (!isValid())
        return false;

    time_t now = time(nullptr);
    struct tm local;
    localtime_r(&now, &local);
    int hour = local.tm_hour;

    if (NIGHT_START_HOUR > NIGHT_END_HOUR)
        return hour >= NIGHT_START_HOUR || hour < NIGHT_END_HOUR;
    return hour >= NIGHT_START_HOUR && hour < NIGHT_END_HOUR;
}

}  /* namespace clock_time */
