/**
 * @file secrets.example.h
 * @brief Credentials template.
 *
 * Copy this file to secrets.h and enter your own values. secrets.h is listed
 * in .gitignore and must never be committed.
 *
 * Copyright 2026 Markus Propach
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

/** Broker address as shown in the EMQX Cloud console under "Overview",
 * host name only, without "mqtts://" or port. */
#define MQTT_HOST            "abc12345.ala.eu-central-1.emqxsl.com"

/* Credentials created under "Access Control" -> "Authentication". */
#define MQTT_USER            "lamp"    /**< MQTT user name */
#define MQTT_PASS            "change-me" /**< MQTT password */

/** Name of your lamp pair: letters, digits and '-' only. Both lamps must use
 * the same name. It also keeps other pairs on the same broker apart. */
#define LAMP_GROUP           "alice-and-bob"

/** Password of the "FriendshipLamp-XXXX" setup hotspot. Empty = open hotspot,
 * otherwise at least 8 characters. */
#define SETUP_AP_PASSWORD    ""
