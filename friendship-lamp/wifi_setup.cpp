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
#include "logger.h"

namespace {

constexpr const char *TAG = "wifi";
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
        LOG_I(TAG, "connecting to \"%s\"", WiFi.SSID().c_str());
        WiFi.begin();
        return;
    }

    String apName = String("FriendshipLamp-") + String(ESP.getChipId() & 0xFFFF, HEX);
    const char *apPassword = strlen(SETUP_AP_PASSWORD) >= MIN_AP_PASSWORD_LENGTH ? SETUP_AP_PASSWORD : nullptr;

    manager.setConfigPortalBlocking(false);
    manager.setSaveConfigCallback([]() { restartAt = millis() + RESTART_DELAY_MS; });
    manager.startConfigPortal(apName.c_str(), apPassword);
    portalActive = true;
    LOG_I(TAG, "no network stored - setup hotspot \"%s\" started", apName.c_str());
}

void loop()
{
    static wl_status_t lastStatus = WL_IDLE_STATUS;
    wl_status_t status = WiFi.status();
    if (!portalActive && status != lastStatus) {
        if (status == WL_CONNECTED)
            LOG_I(TAG, "connected to \"%s\", IP %s, signal %d dBm",
                  WiFi.SSID().c_str(), WiFi.localIP().toString().c_str(), WiFi.RSSI());
        else if (lastStatus == WL_CONNECTED)
            LOG_W(TAG, "connection lost (status %d)", status);
        else if (status == WL_NO_SSID_AVAIL)
            LOG_W(TAG, "network \"%s\" not found", WiFi.SSID().c_str());
        else if (status == WL_WRONG_PASSWORD)
            LOG_E(TAG, "wrong password for \"%s\"", WiFi.SSID().c_str());
        lastStatus = status;
    }

    if (portalActive)
        manager.process();
    if (restartAt != 0 && (int32_t)(millis() - restartAt) > 0) {
        LOG_I(TAG, "credentials saved - restarting");
        ESP.restart();
    }
}

bool isPortalActive()
{
    return portalActive;
}

void eraseCredentials()
{
    LOG_W(TAG, "erasing stored credentials");
    manager.resetSettings();
}

}  /* namespace wifi_setup */
