/**
 * @file wifi_setup.h
 * @brief Wi-Fi connection and setup hotspot (WiFiManager).
 *
 * Copyright 2026 Markus Propach
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

namespace wifi_setup {

/**
 * @brief Connect to the stored Wi-Fi network, or open the setup hotspot.
 *
 * If no network is stored, the hotspot "FriendshipLamp-XXXX" with a captive
 * portal is started. After new credentials were saved there, the lamp
 * restarts and connects.
 */
void begin();

/**
 * @brief Serve the setup portal and restart after new credentials were saved.
 *
 * Call this from loop().
 */
void loop();

/**
 * @brief Check whether the setup hotspot is running.
 * @return true while the setup portal is active.
 */
bool isPortalActive();

/**
 * @brief Forget the stored Wi-Fi credentials.
 *
 * Takes effect after the next restart.
 */
void eraseCredentials();

}  /* namespace wifi_setup */
