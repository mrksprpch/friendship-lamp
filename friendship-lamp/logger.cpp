/**
 * @file logger.cpp
 * @brief Log output on the serial port with uptime, level and module.
 *
 * Copyright 2026 Markus Propach
 * SPDX-License-Identifier: Apache-2.0
 */
#include "logger.h"

#include <Arduino.h>
#include <stdarg.h>

namespace {

constexpr size_t MAX_MESSAGE_LENGTH = 160;

/**
 * @brief Three-letter abbreviation of a log level.
 * @param level One of the LOG_LEVEL_x values.
 * @return "ERR", "WRN", "INF", "DBG" or "???".
 */
const char *levelName(uint8_t level)
{
    switch (level) {
    case LOG_LEVEL_ERROR: return "ERR";
    case LOG_LEVEL_WARN:  return "WRN";
    case LOG_LEVEL_INFO:  return "INF";
    case LOG_LEVEL_DEBUG: return "DBG";
    default:              return "???";
    }
}

}  /* namespace */

namespace logger {

void begin(unsigned long baud)
{
    Serial.begin(baud);
    Serial.println();
}

void write(uint8_t level, const char *tag, PGM_P format, ...)
{
    char message[MAX_MESSAGE_LENGTH];
    va_list args;
    va_start(args, format);
    vsnprintf_P(message, sizeof(message), format, args);
    va_end(args);

    uint32_t ms = millis();
    Serial.printf("[%6lu.%03lu] %s %-7s %s\n",
                  (unsigned long)(ms / 1000), (unsigned long)(ms % 1000),
                  levelName(level), tag, message);
}

}  /* namespace logger */
