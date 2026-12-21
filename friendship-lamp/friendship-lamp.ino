/**
 * @file friendship-lamp.ino
 * @brief Friendship Lamp firmware: main sketch with lamp state and gesture handling.
 *
 * Two lamps that light up in the same colour, wherever they are. Touch one
 * and the other one lights up too. ESP8266 + WS2812B LEDs + MPR121 touch
 * sensor, connected through an MQTT broker over TLS (e.g. EMQX Cloud).
 *
 * Touch gestures:
 *   tap                 send the current colour to the other lamp
 *                       (if the lamp is off, it lights up again in its previous colour)
 *   hold                cycle through colours; release to send the colour,
 *                       both lamps then show it
 *   double tap          switch both lamps off
 *   triple tap          toggle your own lamp in your own colour (local only)
 *   triple tap + hold   pick and store your own colour (local only)
 *   power up, wait for the white pulse, then hold for RESET_HOLD_MS
 *                       erase Wi-Fi credentials and open the setup hotspot
 *
 * Light signals:
 *   rainbow spiral      the other lamp came online
 *   gentle good bye     the other lamp went offline
 *   one short flash     the other lamp received your colour
 *   two red flashes     the other lamp did NOT receive it
 *   pulsing purple      setup hotspot active
 *   pulsing orange      no Wi-Fi or no connection to the broker
 *   pulsing red         broker rejected the credentials or certificate
 *   night time          everything is dimmed (see config.h)
 *
 * Copyright 2026 Markus Propach
 * SPDX-License-Identifier: Apache-2.0
 */
#include <Arduino.h>
#include <EEPROM.h>
#include <ESP8266WiFi.h>
#include <math.h>

#include "clock.h"
#include "config.h"
#include "display.h"
#include "gestures.h"
#include "leds.h"
#include "logger.h"
#include "mqtt_link.h"
#include "touch.h"
#include "wifi_setup.h"

namespace {

constexpr const char *TAG = "lamp";

/* ---- persistent settings ------------------------------------------------ */

constexpr int     EEPROM_SIZE   = 16;
constexpr int     ADDR_MAGIC    = 0;
constexpr int     ADDR_HUE      = 1;   /* two bytes, big endian */
constexpr uint8_t EEPROM_MAGIC  = 0xA5;
constexpr uint16_t DEFAULT_HUE  = 0;   /* red */

/**
 * @brief Load the own colour from EEPROM.
 * @return Stored hue, or DEFAULT_HUE if nothing was stored yet.
 */
uint16_t loadOwnHue()
{
    if (EEPROM.read(ADDR_MAGIC) != EEPROM_MAGIC)
        return DEFAULT_HUE;
    return (EEPROM.read(ADDR_HUE) << 8) | EEPROM.read(ADDR_HUE + 1);
}

/**
 * @brief Store the own colour in EEPROM.
 * @param hue Hue, 0..65535.
 */
void saveOwnHue(uint16_t hue)
{
    EEPROM.write(ADDR_MAGIC, EEPROM_MAGIC);
    EEPROM.write(ADDR_HUE, hue >> 8);
    EEPROM.write(ADDR_HUE + 1, hue & 0xFF);
    EEPROM.commit();
}

/* ---- lamp state --------------------------------------------------------- */

/**
 * @brief State of the lamp.
 *
 * The lamp shows exactly one colour or is off, until somebody changes it.
 * The colour that arrived last wins.
 */
struct Lamp {
    bool on;            /**< lamp is lit */
    uint16_t hue;       /**< colour currently shown */
    bool showsOwn;      /**< lit by triple tap in the own colour */
    uint16_t ownHue;    /**< stored personal colour */
};
Lamp lamp = { false, DEFAULT_HUE, false, DEFAULT_HUE };

uint16_t feedbackHue = 0;   /**< colour of the "delivered" flash */
bool feedbackFlash = false; /**< flash when the partner confirms; off for "off" commands */

/** @brief Colour wheel mode while holding: none, colour to send, or own colour. */
enum class Cycle : uint8_t { None, Send, Own };
Cycle cycle = Cycle::None;
uint16_t cycleStartHue = 0;
uint32_t cycleStartMs = 0;

char deviceId[9];
uint32_t problemSince = 0;

/**
 * @brief Light the lamp in a colour (with a fade).
 * @param hue Hue, 0..65535.
 * @param own true if this is the own colour switched on by a triple tap.
 */
void showHue(uint16_t hue, bool own)
{
    lamp.on = true;
    lamp.hue = hue;
    lamp.showsOwn = own;
    display::setBase(true, hue);
    LOG_I(TAG, "on, hue %u%s", hue, own ? " (own colour)" : "");
}

/**
 * @brief Fade the lamp to dark.
 */
void turnOff()
{
    lamp.on = false;
    display::setBase(false, lamp.hue);
    LOG_I(TAG, "off");
}

/**
 * @brief Send a colour to the partner and remember it for the "delivered" flash.
 * @param hue Hue, 0..65535.
 */
void sendColor(uint16_t hue)
{
    feedbackHue = hue;
    feedbackFlash = true;
    mqtt_link::sendColor(hue);
}

/**
 * @brief Hue of the colour wheel at a given time while holding.
 * @param now Time in ms (millis()).
 * @return Hue that started at the colour shown when the hold began and
 *         turns once every COLOR_CYCLE_S seconds.
 */
uint16_t cycleHue(uint32_t now)
{
    uint32_t elapsed = now - cycleStartMs;
    return cycleStartHue + (uint16_t)(elapsed * 65536ULL / (COLOR_CYCLE_S * 1000UL));
}

/* ---- gestures ----------------------------------------------------------- */

/**
 * @brief React to a finished tap sequence.
 * @param taps Number of taps: 1 = send colour (switching the lamp back on in its
 *             previous colour if it is off), 2 = both off, 3+ = toggle own colour locally.
 */
void onTaps(uint8_t taps)
{
    if (taps == 1) {
        if (!lamp.on)
            showHue(lamp.hue, lamp.showsOwn);   /* back to the colour shown before */
        sendColor(lamp.hue);
    } else if (taps == 2) {
        /* No confirmation flash: a lamp that is off should stay dark.
         * A failed delivery is still shown by two red flashes. */
        turnOff();
        feedbackFlash = false;
        mqtt_link::sendOff();
    } else if (lamp.on && lamp.showsOwn) {
        turnOff();
    } else {
        showHue(lamp.ownHue, true);
    }
}

/**
 * @brief Start the colour wheel.
 * @param tapsBefore Taps right before the hold: 2 or more picks the own colour,
 *                   otherwise a colour to send.
 */
void onHoldStart(uint8_t tapsBefore)
{
    cycle = tapsBefore >= 2 ? Cycle::Own : Cycle::Send;
    cycleStartHue = lamp.on ? lamp.hue : lamp.ownHue;
    cycleStartMs = millis();
}

/**
 * @brief Finish the colour wheel: show the colour, and send or store it.
 * @param liftedAt When the finger was lifted, in ms. The gesture is reported
 *                 slightly later, when the wheel has already moved on.
 */
void onHoldEnd(uint32_t liftedAt)
{
    uint16_t hue = cycleHue(liftedAt);
    bool storeAsOwn = cycle == Cycle::Own || HOLD_SAVES_COLOR;

    if (storeAsOwn) {
        lamp.ownHue = hue;
        saveOwnHue(hue);
        LOG_I(TAG, "own colour stored: hue %u", hue);
    }
    showHue(hue, storeAsOwn);
    display::jumpToBase();
    if (cycle == Cycle::Send)
        sendColor(hue);

    cycle = Cycle::None;
}

/**
 * @brief Poll the gesture recogniser and dispatch its events.
 */
void handleGestures()
{
    gestures::Gesture g = gestures::update();
    switch (g.event) {
    case gestures::Event::Taps:
        onTaps(g.count);
        break;
    case gestures::Event::HoldStart:
        onHoldStart(g.count);
        break;
    case gestures::Event::HoldEnd:
        onHoldEnd(g.time);
        break;
    default:
        break;
    }
}

/* ---- events from the other lamp ---------------------------------------- */

/** @brief Reactions to events from the partner lamp. */
const mqtt_link::Handlers linkHandlers = {
    /* colorReceived  */ [](uint16_t hue) { showHue(hue, false); },
    /* offReceived    */ []() { turnOff(); },
    /* delivered      */ []() { if (feedbackFlash) display::play(display::Effect::Delivered, feedbackHue); },
    /* notDelivered   */ []() { display::play(display::Effect::NotDelivered); },
    /* partnerOnline  */ []() { display::play(display::Effect::PartnerOnline); },
    /* partnerOffline */ []() { display::play(display::Effect::PartnerOffline); },
};

/* ---- status ------------------------------------------------------------- */

/**
 * @brief Determine the connection status to show.
 *
 * Problems are reported only after STATUS_GRACE_MS, to hide short outages.
 * The setup portal is reported at once.
 *
 * @return Status for display::render().
 */
display::Status currentStatus()
{
    display::Status status = display::Status::Ok;
    if (wifi_setup::isPortalActive())
        return display::Status::SetupPortal;
    if (WiFi.status() != WL_CONNECTED)
        status = display::Status::Offline;
    else if (!mqtt_link::isConnected())
        status = mqtt_link::hasFatalError() ? display::Status::Error : display::Status::Offline;

    uint32_t now = millis();
    if (status == display::Status::Ok) {
        problemSince = 0;
        return status;
    }
    if (problemSince == 0)
        problemSince = now;
    return now - problemSince > STATUS_GRACE_MS ? status : display::Status::Ok;
}

/* ---- Wi-Fi reset at power-up ------------------------------------------- */

/**
 * @brief Offer to erase the Wi-Fi credentials right after power-up.
 *
 * The MPR121 calibrates while powering up, so the touch must start after
 * that: the lamp pulses white for RESET_WINDOW_MS, and holding the plate for
 * RESET_HOLD_MS erases the stored credentials and restarts the lamp.
 * Dropouts shorter than 300 ms do not count as releasing the plate.
 */
void offerWifiReset()
{
    constexpr uint32_t PULSE_MS = 1000;
    constexpr uint32_t DROPOUT_MS = 300;   /* short dropouts do not count as release */
    constexpr uint8_t  PULSE_LEVEL = 30;
    constexpr uint8_t  PROGRESS_LEVEL = 40;

    LOG_I(TAG, "Wi-Fi reset: touch and hold while the lamp pulses white");

    uint32_t start = millis();
    while (millis() - start < RESET_WINDOW_MS && !touch::isTouched()) {
        float level = 0.5f - 0.5f * cosf((millis() - start) * 2.0f * PI / PULSE_MS);
        leds::fill(PULSE_LEVEL * level, PULSE_LEVEL * level, PULSE_LEVEL * level);
        leds::show();
        delay(10);
    }

    if (touch::isTouched()) {
        uint32_t pressStart = millis();
        uint32_t lastSeen = pressStart;
        while (millis() - lastSeen < DROPOUT_MS) {
            if (touch::isTouched())
                lastSeen = millis();

            uint32_t held = millis() - pressStart;
            if (held >= RESET_HOLD_MS) {
                LOG_W(TAG, "Wi-Fi reset confirmed");
                for (int i = 0; i < 3; i++) {
                    leds::fill(90, 0, 150);
                    leds::show();
                    delay(200);
                    leds::clear();
                    leds::show();
                    delay(200);
                }
                wifi_setup::eraseCredentials();
                delay(200);
                ESP.restart();
            }

            /* Progress: the LEDs fill up one by one. */
            leds::clear();
            int lit = held * LED_COUNT / RESET_HOLD_MS;
            for (int i = 0; i <= lit && i < LED_COUNT; i++)
                leds::set(i, PROGRESS_LEVEL, PROGRESS_LEVEL, PROGRESS_LEVEL);
            leds::show();
            delay(20);
        }
        LOG_I(TAG, "Wi-Fi reset cancelled");
    }

    leds::clear();
    leds::show();
}

}  /* namespace */

/**
 * @brief Arduino entry point: initialise hardware, Wi-Fi, clock and MQTT.
 */
void setup()
{
    logger::begin(SERIAL_BAUD);
    LOG_I(TAG, "Friendship Lamp %s starting (reset reason: %s)",
          FIRMWARE_VERSION, ESP.getResetReason().c_str());

    leds::begin();
    touch::begin();

    EEPROM.begin(EEPROM_SIZE);
    lamp.ownHue = loadOwnHue();
    showHue(lamp.ownHue, true);

    snprintf(deviceId, sizeof(deviceId), "%06x", ESP.getChipId());
    LOG_I(TAG, "lamp ID %s, %d LEDs, max. %d mA, free heap %u bytes",
          deviceId, LED_COUNT, MAX_MILLIAMPS, ESP.getFreeHeap());

    offerWifiReset();
    wifi_setup::begin();
    clock_time::begin();
    mqtt_link::begin(deviceId, linkHandlers);
}

/**
 * @brief Arduino main loop: network, touch input and LED output.
 */
void loop()
{
    wifi_setup::loop();
    clock_time::loop();
    mqtt_link::loop();
    handleGestures();
    display::render(currentStatus(), cycle != Cycle::None, cycleHue(millis()));
    delay(1);
}
