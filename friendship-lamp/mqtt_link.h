/**
 * @file mqtt_link.h
 * @brief MQTT link to the partner lamp.
 *
 * Topics, all below MQTT_TOPIC_ROOT/LAMP_GROUP/:
 * | Topic           | Payload                        | Meaning                                   |
 * |-----------------|--------------------------------|-------------------------------------------|
 * | `cmd`           | `<sender>,<id>,<hue or off>`   | colour or "off" for the partner           |
 * | `ack`           | `<receiver>,<sender>,<id>`     | receipt for a command                     |
 * | `status/<lamp>` | `online` or `offline`          | retained; "offline" is the last will      |
 *
 * Commands are not retained: a lamp that is switched off does not receive
 * them later.
 *
 * Copyright 2026 Markus Propach
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#include <stdint.h>

namespace mqtt_link {

/**
 * @brief Callbacks for events from the partner lamp.
 *
 * All callbacks are called from mqtt_link::loop() and must not be null.
 */
struct Handlers {
    /** @brief The partner sent a colour. @param hue Hue, 0..65535. */
    void (*colorReceived)(uint16_t hue);
    /** @brief The partner switched both lamps off. */
    void (*offReceived)();
    /** @brief The partner acknowledged the last command. */
    void (*delivered)();
    /** @brief The last command was not acknowledged in time, or could not be sent. */
    void (*notDelivered)();
    /** @brief The partner came online. */
    void (*partnerOnline)();
    /** @brief The partner went offline. */
    void (*partnerOffline)();
};

/**
 * @brief Set up TLS and the MQTT client.
 * @param deviceId Unique ID of this lamp, e.g. the chip ID. Must stay valid.
 * @param handlers Callbacks for events from the partner lamp; copied.
 */
void begin(const char *deviceId, const Handlers &handlers);

/**
 * @brief Connect or reconnect, process messages and acknowledgement timeouts.
 *
 * Call this from loop(). Connection attempts start once Wi-Fi is connected
 * and the clock is set. After a failure they are repeated with growing pauses,
 * from MQTT_RETRY_MS up to MQTT_RETRY_MAX_MS.
 */
void loop();

/**
 * @brief Check the broker connection.
 * @return true while connected to the broker.
 */
bool isConnected();

/**
 * @brief Check whether the last connection attempt failed permanently.
 * @return true if the broker rejected the credentials or the certificate
 *         check failed; retrying will not help.
 */
bool hasFatalError();

/**
 * @brief Send a colour to the partner lamp.
 *
 * The result is reported through Handlers::delivered or Handlers::notDelivered.
 *
 * @param hue Hue, 0..65535.
 */
void sendColor(uint16_t hue);

/**
 * @brief Switch the partner lamp off.
 *
 * The result is reported through Handlers::delivered or Handlers::notDelivered.
 */
void sendOff();

}  /* namespace mqtt_link */
