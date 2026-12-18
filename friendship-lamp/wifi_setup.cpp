/**
 * @file wifi_setup.cpp
 * @brief Wi-Fi connection and setup hotspot (WiFiManager).
 *
 * Copyright 2026 Markus Propach
 * SPDX-License-Identifier: Apache-2.0
 */
#include "wifi_setup.h"

#include <ESP8266WiFi.h>
#include <WiFiManager.h>
#include <string.h>

#include "config.h"

namespace {

constexpr uint32_t RESTART_DELAY_MS = 1500;
constexpr size_t MIN_AP_PASSWORD_LENGTH = 8;

WiFiManager manager;
bool portalActive = false;
uint32_t restartAt = 0;

}  /* namespace */

namespace wifi_setup {

void begin()
{
    WiFi.mode(WIFI_STA);

    if (manager.getWiFiIsSaved()) {
        /* Reconnects on its own after outages. */
        WiFi.begin();
        return;
    }

    String apName = String("FriendshipLamp-") + String(ESP.getChipId() & 0xFFFF, HEX);
    const char *apPassword = strlen(SETUP_AP_PASSWORD) >= MIN_AP_PASSWORD_LENGTH ? SETUP_AP_PASSWORD : nullptr;

    manager.setConfigPortalBlocking(false);
    manager.setSaveConfigCallback([]() { restartAt = millis() + RESTART_DELAY_MS; });
    manager.startConfigPortal(apName.c_str(), apPassword);
    portalActive = true;
    Serial.printf("Setup hotspot: %s\n", apName.c_str());
}

void loop()
{
    if (portalActive)
        manager.process();
    if (restartAt != 0 && (int32_t)(millis() - restartAt) > 0)
        ESP.restart();
}

bool isPortalActive()
{
    return portalActive;
}

void eraseCredentials()
{
    manager.resetSettings();
}

}  /* namespace wifi_setup */
