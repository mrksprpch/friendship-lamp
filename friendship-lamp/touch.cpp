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
#include "logger.h"

namespace {

constexpr const char *TAG = "touch";

/* MPR121 registers, see the NXP MPR121 data sheet. */
constexpr uint8_t REG_OOR_STATUS_L = 0x02;  /* out-of-range status, electrodes 0..7 */
constexpr uint8_t REG_OOR_STATUS_H = 0x03;  /* electrodes 8..11, auto-config flags */
constexpr uint8_t REG_BASELINE_0   = 0x1E;  /* baseline of electrode 0 (upper 8 of 10 bits), +1 per electrode */
constexpr uint8_t REG_MHD_FALLING  = 0x2F;  /* baseline filter, falling direction */
constexpr uint8_t REG_NHD_FALLING  = 0x30;
constexpr uint8_t REG_NCL_FALLING  = 0x31;
constexpr uint8_t REG_FDL_FALLING  = 0x32;
constexpr uint8_t REG_ECR          = 0x5E;  /* electrode configuration (run/stop) */
constexpr uint8_t REG_CDC_0        = 0x5F;  /* charge current of electrode 0, +1 per electrode */
constexpr uint8_t REG_CDT_0        = 0x6C;  /* charge time, two electrodes per register */
constexpr uint8_t REG_AUTOCONFIG_0 = 0x7B;

constexpr uint8_t ECR_STOP          = 0x00;
constexpr uint8_t ECR_ELECTRODES    = 0x0F; /* mask: number of running electrodes, 0 = stopped */
constexpr uint8_t ECR_BASELINE_KEEP = 0x00; /* start with the value in the baseline register */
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
constexpr int      READING_MAX        = 1023; /* 10-bit ADC; a failed I2C read returns 0xFFFF */
constexpr int      BASELINE_INVALID   = 0xFF << 2;  /* baselineData() after a failed I2C read */

/* Recovery after the sensor was reset, e.g. by a static discharge into the plate. */
constexpr uint32_t CHECK_INTERVAL_MS   = 500;   /* check this often that the sensor is running */
constexpr uint32_t RESTART_INTERVAL_MS = 2000;  /* min. time between two attempts to restart it */
constexpr uint8_t  MAX_FAILED_READS    = 20;    /* restart after this many failed reads in a row */

/* After PEAK_HOLD_MS of touching, the peak sinks towards the current difference
 * by 1/PEAK_DECAY per poll (time constant about 0.3 s). A finger that slowly
 * presses less firmly during a long hold then does not count as lifted, while
 * lifting the finger (a drop within a few polls) still does. Short taps keep
 * their full peak, so that the gap between fast taps is detected reliably. */
constexpr int      PEAK_DECAY         = 32;
constexpr uint32_t PEAK_HOLD_MS       = 250;

const uint8_t electrode = TOUCH_ELECTRODE;

Adafruit_MPR121 sensor;
bool sensorRunning = false;

/* Settings to restore when the sensor has to be restarted. */
uint8_t chargeCurrent = 0;   /* result of the calibration in uA, 0 = not calibrated yet */
uint8_t chargeTime = 0;
int idleBaseline = 0;        /* last baseline while not touched, 0 = unknown */

/* State of the touch detector. */
bool touched = false;
int peak = 0;     /* largest difference during the current touch, slowly decaying */
int trough = 0;   /* smallest difference since the last release */
uint32_t touchStart = 0;   /* time the current touch started, in ms */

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
 * @brief Log the result of the MPR121 auto-configuration (debug level).
 */
void printDiagnostics()
{
    uint8_t oorLow = sensor.readRegister8(REG_OOR_STATUS_L);
    uint8_t oorHigh = sensor.readRegister8(REG_OOR_STATUS_H);
    uint8_t current = sensor.readRegister8(REG_CDC_0 + electrode) & 0x3F;
    uint8_t time = (sensor.readRegister8(chargeTimeRegister()) >> chargeTimeShift()) & 0x07;

    LOG_D(TAG, "auto-config: electrode %u, %u uA, step %u, baseline %d, reading %d",
          electrode, current, time,
          sensor.baselineData(electrode), sensor.filteredData(electrode));
    if ((((uint16_t)oorHigh << 8) | oorLow) & (1u << electrode))
        LOG_D(TAG, "auto-config: electrode out of range");
    if (oorHigh & AUTOCONFIG_FAILED)
        LOG_D(TAG, "auto-config failed (usually caused by unused electrodes)");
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
 * @return Filtered reading after settling, 0..1023; 0 if it could not be read.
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
    uint16_t reading = sensor.filteredData(electrode);
    return reading > READING_MAX ? 0 : reading;   /* 0xFFFF: I2C error */
}

/**
 * @brief Value for the electrode configuration register that starts the measurement.
 *
 * Runs only electrodes 0..TOUCH_ELECTRODE, unused ones would fail auto-config.
 *
 * @param baselineMode ECR_BASELINE_INIT or ECR_BASELINE_KEEP.
 * @return Register value.
 */
uint8_t runMode(uint8_t baselineMode) { return baselineMode | (electrode + 1); }

/**
 * @brief Start measuring with the calibrated charge current and time.
 *
 * Also slows down how fast the baseline follows a falling reading, so that a
 * finger held on the plate does not fade into the baseline.
 *
 * @param baselineMode ECR_BASELINE_INIT or ECR_BASELINE_KEEP.
 */
void startMeasuring(uint8_t baselineMode)
{
    sensor.writeRegister(REG_ECR, ECR_STOP);
    sensor.writeRegister(REG_MHD_FALLING, 0x01);
    sensor.writeRegister(REG_NHD_FALLING, 0x01);
    sensor.writeRegister(REG_NCL_FALLING, 0xFF);
    sensor.writeRegister(REG_FDL_FALLING, 0x0A);

    measure(runMode(baselineMode), chargeCurrent, chargeTime);
}

/**
 * @brief Choose charge current and time for an untouched reading of about CALIBRATION_TARGET.
 *
 * The MPR121 auto-configuration often picks values that are far too low for
 * large touch plates.
 */
void calibrate()
{
    const uint8_t ecr = runMode(ECR_BASELINE_INIT);

    uint8_t bestCurrent = MAX_CHARGE_CURRENT;
    uint8_t bestTime = 1;
    uint16_t bestReading = 0;

    for (uint8_t time = 1; time <= MAX_CHARGE_TIME; time++) {
        uint16_t reading = measure(ecr, MAX_CHARGE_CURRENT, time);
        LOG_D(TAG, "calibration: %u uA, step %u -> %u", MAX_CHARGE_CURRENT, time, reading);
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
            LOG_D(TAG, "calibration: %u uA, step %u -> %u", current, time, adjusted);
            if (adjusted < CALIBRATION_MAX) {
                bestCurrent = current;
                bestTime = time;
                bestReading = adjusted;
            }
            break;
        }
    }

    chargeCurrent = bestCurrent;
    chargeTime = bestTime;
    startMeasuring(ECR_BASELINE_INIT);
    LOG_I(TAG, "calibrated: %u uA, step %u, reading %u", bestCurrent, bestTime, bestReading);
    if (bestReading < READING_TOO_LOW)
        LOG_W(TAG, "reading too low - short to GND or plate far too large?");
}

/**
 * @brief Find and configure the sensor.
 * @return true if the sensor answered.
 */
bool initSensor()
{
    return sensor.begin(TOUCH_I2C_ADDRESS, &Wire, TOUCH_THRESHOLD, RELEASE_THRESHOLD);
}

/**
 * @brief Restart a sensor that was reset, stopped or disconnected.
 *
 * Restores the calibration and the baseline from before instead of measuring
 * them again, because the plate is probably being touched right now. Takes
 * about 0.15 s and is tried at most every RESTART_INTERVAL_MS. The touch state
 * is kept if the restart works, so that a running hold continues.
 *
 * @param now Current time in ms.
 */
void restartSensor(uint32_t now)
{
    static uint32_t lastRestart = 0;
    static bool reported = false;

    if (lastRestart != 0 && now - lastRestart < RESTART_INTERVAL_MS) {
        touched = false;
        return;
    }
    lastRestart = now;

    Wire.status();   /* frees the data line if the sensor got stuck in a transfer */
    if (!initSensor()) {
        touched = false;
        if (!reported)
            LOG_E(TAG, "MPR121 does not answer - trying again every %lu s",
                  (unsigned long)(RESTART_INTERVAL_MS / 1000));
        reported = true;
        return;
    }
    reported = false;

    if (!TOUCH_CALIBRATE) {
        delay(SETTLE_MS);
    } else if (chargeCurrent == 0) {
        calibrate();   /* the sensor was missing at power-up */
    } else if (idleBaseline == 0) {
        startMeasuring(ECR_BASELINE_INIT);
    } else {
        sensor.writeRegister(REG_ECR, ECR_STOP);
        sensor.writeRegister(REG_BASELINE_0 + electrode, idleBaseline >> 2);
        startMeasuring(ECR_BASELINE_KEEP);
    }
    sensorRunning = true;
    LOG_W(TAG, "MPR121 restarted: baseline %d, reading %d",
          sensor.baselineData(electrode), sensor.filteredData(electrode));
}

/**
 * @brief Check whether the sensor is still measuring.
 *
 * A reset or an overcurrent puts the MPR121 into stop mode. It still answers
 * then, but reports no touches any more. After a reset all readings are 0, so
 * that is checked at once, otherwise every CHECK_INTERVAL_MS.
 *
 * @param now Current time in ms.
 * @param baseline Current baseline value.
 * @param reading Current filtered reading.
 * @return false if the sensor has stopped.
 */
bool isMeasuring(uint32_t now, int baseline, int reading)
{
    static uint32_t lastCheck = 0;
    if (baseline != 0 && reading != 0 && now - lastCheck < CHECK_INTERVAL_MS)
        return true;
    lastCheck = now;
    return (sensor.readRegister8(REG_ECR) & ECR_ELECTRODES) != 0;
}

/**
 * @brief Update the touch state from a new reading.
 *
 * A touch starts when the difference rises above TOUCH_THRESHOLD and above
 * the lowest difference since the last release. It ends when the difference
 * drops below RELEASE_THRESHOLD or below RELEASE_PERCENT of the peak
 * (HOLD_RELEASE_PERCENT once the touch is a hold). The peak slowly follows a
 * falling difference (see PEAK_DECAY), so only a fast drop ends the touch.
 *
 * @param now Current time in ms.
 * @param difference Baseline minus filtered reading; larger means closer finger.
 */
void updateDetector(uint32_t now, int difference)
{
    if (!touched) {
        if (difference < trough)
            trough = difference;
        if (difference > TOUCH_THRESHOLD && difference > trough + TOUCH_THRESHOLD) {
            touched = true;
            touchStart = now;
            peak = difference;
        }
    } else {
        if (difference > peak)
            peak = difference;
        else if (now - touchStart > PEAK_HOLD_MS)
            peak -= (peak - difference) / PEAK_DECAY;
        int percent = now - touchStart > HOLD_MS ? HOLD_RELEASE_PERCENT : RELEASE_PERCENT;
        if (difference < RELEASE_THRESHOLD || difference < peak * percent / 100) {
            touched = false;
            trough = difference;
        }
    }
    if (trough < 0)
        trough = 0;
}

#if TOUCH_DEBUG
/**
 * @brief Log the largest difference of the last 0.5 s (TOUCH_DEBUG only).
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
        LOG_I(TAG, "baseline %d, reading %d, max. difference %d%s",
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
    sensorRunning = initSensor();
    if (!sensorRunning) {
        LOG_E(TAG, "MPR121 not found - check wiring (SDA, SCL, 3V3, GND, ADD to GND)");
        return false;
    }

    LOG_I(TAG, "MPR121 found at 0x%02X, electrode %u", TOUCH_I2C_ADDRESS, electrode);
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
    static uint8_t failedReads = 0;

    uint32_t now = millis();
    if (lastPoll != 0 && now - lastPoll < POLL_INTERVAL_MS)
        return touched;
    lastPoll = now;

    if (!sensorRunning) {
        restartSensor(now);
        return touched;
    }

    int baseline = sensor.baselineData(electrode);
    int reading = sensor.filteredData(electrode);
    if (baseline == BASELINE_INVALID)
        baseline = sensor.baselineData(electrode);   /* most likely a failed read, try again */
    if (reading > READING_MAX) {
        /* I2C error: keep the last state instead of reporting a phantom touch. */
        if (++failedReads >= MAX_FAILED_READS) {
            LOG_W(TAG, "MPR121 cannot be read - restarting it");
            failedReads = 0;
            sensorRunning = false;
        }
        return touched;
    }
    failedReads = 0;

    if (!isMeasuring(now, baseline, reading)) {
        LOG_W(TAG, "MPR121 has stopped (static discharge?) - restarting it");
        sensorRunning = false;
        restartSensor(now);
        return touched;
    }

    updateDetector(now, baseline - reading);
    if (!touched)
        idleBaseline = baseline;

#if TOUCH_DEBUG
    debugPrint(now, baseline, reading);
#endif
    return touched;
}

}  /* namespace touch */
