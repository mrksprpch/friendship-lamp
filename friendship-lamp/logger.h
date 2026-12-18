/**
 * @file logger.h
 * @brief Log output on the serial port with uptime, level and module.
 *
 * Example output:
 * @code
 * [    12.345] INF mqtt    connected to broker
 * [    13.002] WRN wifi    connection lost
 * @endcode
 *
 * Messages above LOG_LEVEL (config.h) are removed at compile time. Format
 * strings are kept in flash to save RAM.
 *
 * Copyright 2026 Markus Propach
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#include <pgmspace.h>
#include <stdint.h>

#include "config.h"

#define LOG_LEVEL_NONE   0  /**< no output */
#define LOG_LEVEL_ERROR  1  /**< failures that stop a feature from working */
#define LOG_LEVEL_WARN   2  /**< problems the lamp can recover from */
#define LOG_LEVEL_INFO   3  /**< normal operation: connections, colours, gestures */
#define LOG_LEVEL_DEBUG  4  /**< details for troubleshooting */

/** @brief Log an error. @param tag Module name. @param fmt printf format string literal. */
#define LOG_E(tag, fmt, ...) LOG_AT(LOG_LEVEL_ERROR, tag, fmt, ##__VA_ARGS__)
/** @brief Log a warning. @param tag Module name. @param fmt printf format string literal. */
#define LOG_W(tag, fmt, ...) LOG_AT(LOG_LEVEL_WARN, tag, fmt, ##__VA_ARGS__)
/** @brief Log an information. @param tag Module name. @param fmt printf format string literal. */
#define LOG_I(tag, fmt, ...) LOG_AT(LOG_LEVEL_INFO, tag, fmt, ##__VA_ARGS__)
/** @brief Log a debug message. @param tag Module name. @param fmt printf format string literal. */
#define LOG_D(tag, fmt, ...) LOG_AT(LOG_LEVEL_DEBUG, tag, fmt, ##__VA_ARGS__)

/** @brief Log at a given level if it is enabled by LOG_LEVEL. */
#define LOG_AT(level, tag, fmt, ...)                                   \
    do {                                                               \
        if ((level) <= LOG_LEVEL)                                      \
            logger::write((level), (tag), PSTR(fmt), ##__VA_ARGS__);   \
    } while (0)

namespace logger {

/**
 * @brief Start the serial port for log output.
 * @param baud Baud rate of the serial monitor.
 */
void begin(unsigned long baud);

/**
 * @brief Write one log line. Use the LOG_x macros instead of calling this directly.
 * @param level One of the LOG_LEVEL_x values.
 * @param tag Short module name, e.g. "mqtt".
 * @param format printf format string in flash (PSTR).
 * @param ... Format arguments.
 */
void write(uint8_t level, const char *tag, PGM_P format, ...) __attribute__((format(printf, 3, 4)));

}  /* namespace logger */
