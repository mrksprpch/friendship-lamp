/**
 * @file config.h
 * @brief Configuration.
 *
 * Both lamps of a pair run the same firmware with the same configuration.
 * They tell each other apart automatically by the ESP8266 chip ID.
 *
 * Credentials (MQTT broker, setup hotspot password) are kept in secrets.h,
 * which is not part of the repository. Copy secrets.example.h to secrets.h
 * and fill in your own values.
 *
 * Copyright 2026 Markus Propach
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#if __has_include("secrets.h")
#include "secrets.h"
#else
#error "secrets.h not found: copy secrets.example.h to secrets.h and enter your credentials."
#endif

/* ---- General ------------------------------------------------------------ */

#define FIRMWARE_VERSION     "1.0.0"   /**< shown in the log at start-up */
#define SERIAL_BAUD          115200    /**< baud rate of the serial monitor */
/** Log detail: LOG_LEVEL_ERROR, _WARN, _INFO or _DEBUG (see logger.h). */
#define LOG_LEVEL            LOG_LEVEL_INFO

/* ---- MQTT --------------------------------------------------------------- */

#define MQTT_PORT            8883      /**< MQTT over TLS */
#define MQTT_TOPIC_ROOT      "friendship-lamp" /**< first topic level; must be the same on both lamps */
#define MQTT_KEEPALIVE_S     5         /**< partner goes "offline" ~1.5x this after losing power */
#define MQTT_RETRY_MS        5000      /**< first pause between connection attempts */
#define MQTT_RETRY_MAX_MS    60000     /**< the pause doubles after each failure up to this */

/* ---- LEDs --------------------------------------------------------------- */

#define LED_PIN              D2        /**< GPIO4, via a 330 ohm resistor to DIN */
#define LED_COUNT            30        /**< number of WS2812B LEDs */
/** Mounting direction: 0 = first LED (data input) at the bottom of the lamp,
 *  1 = first LED at the top. Directional animations then run the right way. */
#define LED_STRIP_REVERSED   0

/**
 * Current limit in mA for LEDs and ESP8266 together. The firmware dims the
 * LEDs automatically so that this budget is never exceeded.
 *   400  - LEDs powered from the NodeMCU's VIN pin (USB socket of the board).
 *          The board's protection diode and thin traces allow no more.
 *   900  - LEDs and NodeMCU powered directly from a 5 V / 1 A supply.
 *   1300 - same, with a 5 V / 1.5 A supply.
 *   1800 - same, with a 5 V / 2 A supply.
 */
#define MAX_MILLIAMPS        1800
#define MAX_BRIGHTNESS       255       /**< 0..255, applied on top of the current limit */

/* ---- Touch sensor (MPR121) ---------------------------------------------- */

#define TOUCH_SDA_PIN        D6        /**< GPIO12 */
#define TOUCH_SCL_PIN        D5        /**< GPIO14 */
#define TOUCH_I2C_ADDRESS    0x5A      /**< ADD pin connected to GND */
#define TOUCH_ELECTRODE      0         /**< 0..11, electrode the touch plate is wired to */

/**
 * Detection thresholds, in MPR121 counts (baseline minus measured value).
 * A touch starts when the difference rises above TOUCH_THRESHOLD. It ends when
 * the difference drops below RELEASE_THRESHOLD or below RELEASE_PERCENT of the
 * peak of the current touch. The relative rule lets large touch plates detect
 * the short gap of a fast double tap. Once a touch has become a hold (HOLD_MS),
 * the more tolerant HOLD_RELEASE_PERCENT applies, so that pressing less firmly
 * does not end the hold.
 */
#define TOUCH_THRESHOLD      40        /**< difference that starts a touch */
#define RELEASE_THRESHOLD    20        /**< difference below which a touch always ends */
#define RELEASE_PERCENT      60        /**< touch ends below this share (%) of its peak */
#define HOLD_RELEASE_PERCENT 25        /**< same, but during a hold */

#define TOUCH_CALIBRATE      1         /**< 1 = own charge calibration instead of MPR121 auto-config */
#define TOUCH_DEBUG          0         /**< 1 = log sensor readings every 0.5 s */

/* ---- Behaviour ---------------------------------------------------------- */

#define FADE_MS              1500      /**< duration of colour transitions */
#define HOLD_MS              700       /**< touch longer than this starts the colour cycle */
#define MULTI_TAP_MS         450       /**< max. pause between taps of a double/triple tap */
#define COLOR_CYCLE_S        6         /**< time for one full turn of the colour wheel */
#define HOLD_SAVES_COLOR     0         /**< 1 = colour chosen by holding also becomes your own colour */
#define ACK_TIMEOUT_MS       5000      /**< wait this long for the partner's acknowledgement */
#define STATUS_GRACE_MS      10000     /**< show connection problems only after this time */
#define STATUS_BRIGHTNESS    120       /**< brightness of status animations, 0..255 */

/** Wi-Fi reset: after power-up the lamp pulses white for RESET_WINDOW_MS.
 * Touching it during that time and holding for RESET_HOLD_MS erases the
 * stored Wi-Fi credentials and starts the setup hotspot. */
#define RESET_WINDOW_MS      1000      /**< time window to start touching, in ms */
#define RESET_HOLD_MS        2000      /**< hold this long to erase the credentials, in ms */

/* ---- Night mode --------------------------------------------------------- */

#define TIMEZONE             "CET-1CEST,M3.5.0,M10.5.0/3" /**< POSIX TZ string, here Europe/Berlin */
#define NTP_SERVER_1         "pool.ntp.org" /**< primary NTP server */
#define NTP_SERVER_2         "time.google.com" /**< fallback NTP server */
#define NIGHT_START_HOUR     22        /**< dim from 22:00 ... */
#define NIGHT_END_HOUR       7         /**< ... until 07:00 */
#define NIGHT_PERCENT        35        /**< brightness at night, in percent */
