/**
 * @file touch.cpp
 * @brief Capacitive touch input via an MPR121 sensor.
 *
 * Instead of the MPR121's own touch status, the firmware evaluates the
 * readings itself: with large plates the reading stays far from the baseline
 * while the finger is lifted only a few millimetres, so a fixed release
 * threshold misses the gap of a fast double tap. See RELEASE_PERCENT in config.h.
 *
 * Copyright 2026 Markus Propach
 * SPDX-License-Identifier: Apache-2.0
 */
#include "touch.h"

#include <Arduino.h>
#include <Adafruit_MPR121.h>
#include <Wire.h>

#include "config.h"

namespace {

/* MPR121 registers, see the NXP MPR121 data sheet. */
constexpr uint8_t REG_OOR_STATUS_L = 0x02;  /* out-of-range status, electrodes 0..7 */
constexpr uint8_t REG_OOR_STATUS_H = 0x03;  /* electrodes 8..11, auto-config flags */
constexpr uint8_t REG_MHD_FALLING  = 0x2F;  /* baseline filter, falling direction */
constexpr uint8_t REG_NHD_FALLING  = 0x30;
constexpr uint8_t REG_NCL_FALLING  = 0x31;
constexpr uint8_t REG_FDL_FALLING  = 0x32;
constexpr uint8_t REG_ECR          = 0x5E;  /* electrode configuration (run/stop) */
constexpr uint8_t REG_CDC_0        = 0x5F;  /* charge current of electrode 0, +1 per electrode */
constexpr uint8_t REG_CDT_0        = 0x6C;  /* charge time, two electrodes per register */
constexpr uint8_t REG_AUTOCONFIG_0 = 0x7B;

constexpr uint8_t ECR_STOP          = 0x00;
constexpr uint8_t ECR_BASELINE_INIT = 0x80; /* load baseline from first reading */
constexpr uint8_t AUTOCONFIG_FAILED = 0xC0; /* ACFF | ARFF */

constexpr uint8_t  MAX_CHARGE_CURRENT = 63;   /* uA */
constexpr uint8_t  MAX_CHARGE_TIME    = 7;    /* 0.5 us * 2^(n-1) */
constexpr uint16_t CALIBRATION_TARGET = 600;  /* aim for this reading, ADC range is 0..1023 */
constexpr uint16_t CALIBRATION_MIN    = 450;
constexpr uint16_t CALIBRATION_MAX    = 900;
constexpr uint16_t READING_TOO_LOW    = 200;
constexpr uint32_t POLL_INTERVAL_MS   = 10;
constexpr uint32_t SETTLE_MS          = 80;

const uint8_t electrode = TOUCH_ELECTRODE;

Adafruit_MPR121 sensor;
bool sensorFound = false;

/* State of the touch detector. */
bool touched = false;
int peak = 0;     /* largest difference during the current touch */
int trough = 0;   /* smallest difference since the last release */

/**
 * @brief Register that holds the charge time of the touch electrode.
 * @return Register address (two electrodes share one register).
 */
uint8_t chargeTimeRegister()       { return REG_CDT_0 + electrode / 2; }
/**
 * @brief Bit position of the electrode's charge time within its register.
 * @return 0 for even, 4 for odd electrodes.
 */
uint8_t chargeTimeShift()          { return (electrode % 2) ? 4 : 0; }

/**
 * @brief Print the result of the MPR121 auto-configuration to the serial port.
 */
void printDiagnostics()
{
    uint8_t oorLow = sensor.readRegister8(REG_OOR_STATUS_L);
    uint8_t oorHigh = sensor.readRegister8(REG_OOR_STATUS_H);
    uint8_t current = sensor.readRegister8(REG_CDC_0 + electrode) & 0x3F;
    uint8_t time = (sensor.readRegister8(chargeTimeRegister()) >> chargeTimeShift()) & 0x07;

    Serial.printf("Touch: electrode %u, charge %u uA, time step %u, baseline %d, reading %d\n",
                  electrode, current, time,
                  sensor.baselineData(electrode), sensor.filteredData(electrode));
    if ((((uint16_t)oorHigh << 8) | oorLow) & (1u << electrode))
        Serial.println(F("Touch: electrode out of range after auto-configuration"));
    if (oorHigh & AUTOCONFIG_FAILED)
        Serial.println(F("Touch: auto-configuration failed (usually caused by unused electrodes)"));
}

/**
 * @brief Measure the electrode with a fixed charge current and charge time.
 *
 * Register writes require stop mode, so the sensor is stopped, configured
 * and restarted.
 *
 * @param ecr Value for the electrode configuration register to run with.
 * @param current Charge current in uA, 1..63.
 * @param time Charge time step, 1..7 (0.5 us * 2^(time-1)).
 * @return Filtered reading after settling, 0..1023.
 */
uint16_t measure(uint8_t ecr, uint8_t current, uint8_t time)
{
    sensor.writeRegister(REG_ECR, ECR_STOP);
    sensor.writeRegister(REG_AUTOCONFIG_0, 0x00);
    sensor.writeRegister(REG_CDC_0 + electrode, current);

    uint8_t reg = sensor.readRegister8(chargeTimeRegister());
    reg = (reg & ~(0x07 << chargeTimeShift())) | (time << chargeTimeShift());
    sensor.writeRegister(chargeTimeRegister(), reg);

    sensor.writeRegister(REG_ECR, ecr);
    delay(SETTLE_MS);
    return sensor.filteredData(electrode);
}

/**
 * @brief Choose charge current and time for an untouched reading of about CALIBRATION_TARGET.
 *
 * The MPR121 auto-configuration often picks values that are far too low for
 * large touch plates. Also slows down how fast the baseline follows a falling
 * reading, so that a finger held on the plate does not fade into the baseline.
 */
void calibrate()
{
    /* Run only electrodes 0..TOUCH_ELECTRODE, unused ones would fail auto-config. */
    uint8_t ecr = ECR_BASELINE_INIT | (electrode + 1);

    uint8_t bestCurrent = MAX_CHARGE_CURRENT;
    uint8_t bestTime = 1;
    uint16_t bestReading = 0;

    for (uint8_t time = 1; time <= MAX_CHARGE_TIME; time++) {
        uint16_t reading = measure(ecr, MAX_CHARGE_CURRENT, time);
        Serial.printf("Touch calibration: %u uA, step %u -> %u\n", MAX_CHARGE_CURRENT, time, reading);
        if (reading > bestReading) {
            bestReading = reading;
            bestCurrent = MAX_CHARGE_CURRENT;
            bestTime = time;
        }
        if (reading >= CALIBRATION_MIN) {
            /* Enough headroom: scale the current down towards the target. */
            uint8_t current = constrain((uint32_t)MAX_CHARGE_CURRENT * CALIBRATION_TARGET / reading,
                                        1, MAX_CHARGE_CURRENT);
            uint16_t adjusted = measure(ecr, current, time);
            Serial.printf("Touch calibration: %u uA, step %u -> %u\n", current, time, adjusted);
            if (adjusted < CALIBRATION_MAX) {
                bestCurrent = current;
                bestTime = time;
                bestReading = adjusted;
            }
            break;
        }
    }

    /* Let the baseline follow a falling reading only very slowly. Otherwise
     * a finger held on the plate would fade into the baseline. */
    sensor.writeRegister(REG_ECR, ECR_STOP);
    sensor.writeRegister(REG_MHD_FALLING, 0x01);
    sensor.writeRegister(REG_NHD_FALLING, 0x01);
    sensor.writeRegister(REG_NCL_FALLING, 0xFF);
    sensor.writeRegister(REG_FDL_FALLING, 0x0A);

    measure(ecr, bestCurrent, bestTime);
    Serial.printf("Touch: using %u uA, step %u, reading %u\n", bestCurrent, bestTime, bestReading);
    if (bestReading < READING_TOO_LOW)
        Serial.println(F("Touch: reading still too low - short to GND or plate far too large?"));
}

/**
 * @brief Update the touch state from a new reading.
 *
 * A touch starts when the difference rises above TOUCH_THRESHOLD and above
 * the lowest difference since the last release. It ends when the difference
 * drops below RELEASE_THRESHOLD or below RELEASE_PERCENT of the peak.
 *
 * @param difference Baseline minus filtered reading; larger means closer finger.
 */
void updateDetector(int difference)
{
    if (!touched) {
        if (difference < trough)
            trough = difference;
        if (difference > TOUCH_THRESHOLD && difference > trough + TOUCH_THRESHOLD) {
            touched = true;
            peak = difference;
        }
    } else {
        if (difference > peak)
            peak = difference;
        if (difference < RELEASE_THRESHOLD || difference < peak * RELEASE_PERCENT / 100) {
            touched = false;
            trough = difference;
        }
    }
    if (trough < 0)
        trough = 0;
}

#if TOUCH_DEBUG
/**
 * @brief Print the largest difference of the last 0.5 s (TOUCH_DEBUG only).
 * @param now Current time in ms.
 * @param baseline Current baseline value.
 * @param reading Current filtered reading.
 */
void debugPrint(uint32_t now, int baseline, int reading)
{
    static uint32_t lastPrint = 0;
    static int maxDifference = INT16_MIN;
    static int baselineAtMax = 0;
    static int readingAtMax = 0;
    static bool anyTouch = false;

    if (baseline - reading > maxDifference) {
        maxDifference = baseline - reading;
        baselineAtMax = baseline;
        readingAtMax = reading;
    }
    anyTouch |= touched;

    if (now - lastPrint > 500) {
        lastPrint = now;
        Serial.printf("Touch: baseline %d, reading %d, max. difference %d%s\n",
                      baselineAtMax, readingAtMax, maxDifference, anyTouch ? " (touched)" : "");
        maxDifference = INT16_MIN;
        anyTouch = false;
    }
}
#endif

}  /* namespace */

namespace touch {

bool begin()
{
    Wire.begin(TOUCH_SDA_PIN, TOUCH_SCL_PIN);
    sensorFound = sensor.begin(TOUCH_I2C_ADDRESS, &Wire, TOUCH_THRESHOLD, RELEASE_THRESHOLD);
    if (!sensorFound) {
        Serial.println(F("Touch: MPR121 not found - check wiring (SDA, SCL, 3V3, GND, ADD to GND)"));
        return false;
    }

    Serial.println(F("Touch: MPR121 found"));
    delay(100);
    printDiagnostics();
    if (TOUCH_CALIBRATE)
        calibrate();
    return true;
}

/*
 * Own detection instead of the MPR121 touch status: with large plates the
 * reading stays far from the baseline while the finger is only lifted a few
 * millimetres, so a fixed release threshold misses the gap of a fast double
 * tap. See RELEASE_PERCENT in config.h.
 */
bool isTouched()
{
    static uint32_t lastPoll = 0;

    if (!sensorFound)
        return false;

    uint32_t now = millis();
    if (lastPoll != 0 && now - lastPoll < POLL_INTERVAL_MS)
        return touched;
    lastPoll = now;

    int baseline = sensor.baselineData(electrode);
    int reading = sensor.filteredData(electrode);
    updateDetector(baseline - reading);

#if TOUCH_DEBUG
    debugPrint(now, baseline, reading);
#endif
    return touched;
}

}  /* namespace touch */
