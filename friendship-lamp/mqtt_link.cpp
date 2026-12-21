/**
 * @file mqtt_link.cpp
 * @brief MQTT link to the partner lamp.
 *
 * Copyright 2026 Markus Propach
 * SPDX-License-Identifier: Apache-2.0
 */
#include "mqtt_link.h"

#include <ESP8266WiFi.h>
#include <PubSubClient.h>
#include <WiFiClientSecure.h>
#include <string.h>

#include "ca_certs.h"
#include "clock.h"
#include "config.h"
#include "logger.h"

namespace {

constexpr const char *TAG = "mqtt";
constexpr uint16_t SOCKET_TIMEOUT_S    = 10;
constexpr uint8_t  MAX_DIAGNOSTIC_RUNS = 3;
constexpr size_t   MAX_MESSAGE_LENGTH  = 64;

enum class Partner : uint8_t { Unknown, Online, Offline };

BearSSL::X509List trustAnchors(CA_CERTS);
WiFiClientSecure tlsClient;
PubSubClient mqtt(tlsClient);

mqtt_link::Handlers handlers;
const char *ownId = "";
String topicCommand;
String topicAck;
String topicStatusPrefix;
String topicOwnStatus;

Partner partner = Partner::Unknown;
bool fatalError = false;

bool awaitingAck = false;
uint16_t pendingId = 0;
uint32_t sentAt = 0;

/* ---- outgoing ---------------------------------------------------------- */

/**
 * @brief Publish a command for the partner and wait for its acknowledgement.
 *
 * Reports Handlers::notDelivered at once if this lamp is offline or the
 * partner is known to be offline.
 *
 * @param value Command value: a hue as decimal number, or "off".
 */
void publishCommand(const char *value)
{
    if (!mqtt.connected()) {
        LOG_W(TAG, "not connected - command \"%s\" not sent", value);
        awaitingAck = false;
        handlers.notDelivered();
        return;
    }

    pendingId = (uint16_t)(os_random() & 0xFFFF);

    char payload[40];
    snprintf(payload, sizeof(payload), "%s,%u,%s", ownId, pendingId, value);
    mqtt.publish(topicCommand.c_str(), payload, false);
    LOG_I(TAG, "sent %s", payload);

    if (partner == Partner::Offline) {
        /* The partner is known to be switched off. */
        LOG_W(TAG, "partner is offline - not delivered");
        awaitingAck = false;
        handlers.notDelivered();
    } else {
        awaitingAck = true;
        sentAt = millis();
    }
}

/* ---- incoming ---------------------------------------------------------- */

/**
 * @brief Handle a command from the partner and acknowledge it.
 * @param message Payload "<sender>,<id>,<hue|off>"; modified by strtok().
 */
void handleCommand(char *message)
{
    char *sender = strtok(message, ",");
    char *id = strtok(nullptr, ",");
    char *value = strtok(nullptr, ",");
    if (!sender || !id || !value || strcmp(sender, ownId) == 0)
        return;

    LOG_I(TAG, "received %s from %s", value, sender);
    if (strcmp(value, "off") == 0)
        handlers.offReceived();
    else
        handlers.colorReceived((uint16_t)strtoul(value, nullptr, 10));

    partner = Partner::Online;

    char ack[40];
    snprintf(ack, sizeof(ack), "%s,%s,%s", ownId, sender, id);
    mqtt.publish(topicAck.c_str(), ack, false);
}

/**
 * @brief Handle an acknowledgement for one of our commands.
 * @param message Payload "<receiver>,<sender>,<id>"; modified by strtok().
 */
void handleAck(char *message)
{
    char *receiver = strtok(message, ",");
    char *sender = strtok(nullptr, ",");
    char *id = strtok(nullptr, ",");
    if (!receiver || !sender || !id || strcmp(sender, ownId) != 0)
        return;

    if (awaitingAck && (uint16_t)strtoul(id, nullptr, 10) == pendingId) {
        LOG_I(TAG, "delivered (acknowledged by %s after %lu ms)", receiver,
              (unsigned long)(millis() - sentAt));
        awaitingAck = false;
        handlers.delivered();
    }
}

/**
 * @brief Handle an online/offline announcement.
 * @param lamp ID of the lamp the status belongs to.
 * @param state "online" or "offline".
 */
void handleStatus(const char *lamp, const char *state)
{
    if (strcmp(lamp, ownId) == 0)
        return;

    LOG_I(TAG, "lamp %s is %s", lamp, state);
    if (strcmp(state, "online") == 0) {
        if (partner != Partner::Online)
            handlers.partnerOnline();
        partner = Partner::Online;
    } else if (strcmp(state, "offline") == 0) {
        if (partner == Partner::Online)
            handlers.partnerOffline();
        partner = Partner::Offline;
    }
}

/**
 * @brief PubSubClient callback: dispatch an incoming message by topic.
 * @param topic Topic the message was published to.
 * @param payload Message payload, not null-terminated.
 * @param length Payload length in bytes.
 */
void onMessage(char *topic, byte *payload, unsigned int length)
{
    char message[MAX_MESSAGE_LENGTH];
    if (length >= sizeof(message)) {
        LOG_W(TAG, "message on %s too long (%u bytes), ignored", topic, length);
        return;
    }
    memcpy(message, payload, length);
    message[length] = '\0';
    LOG_D(TAG, "message on %s: %s", topic, message);

    if (topicCommand == topic)
        handleCommand(message);
    else if (topicAck == topic)
        handleAck(message);
    else if (strncmp(topic, topicStatusPrefix.c_str(), topicStatusPrefix.length()) == 0)
        handleStatus(topic + topicStatusPrefix.length(), message);
}

/* ---- connection -------------------------------------------------------- */

/**
 * @brief Explain why the broker cannot be reached at all.
 *
 * Checks host name format, DNS, TCP port and TLS and prints the result.
 * Runs at most MAX_DIAGNOSTIC_RUNS times.
 */
void diagnoseConnection()
{
    static uint8_t runs = 0;
    if (runs >= MAX_DIAGNOSTIC_RUNS)
        return;
    runs++;

    LOG_W(TAG, "diagnosis: host \"%s\", port %d, free heap %u bytes",
          MQTT_HOST, MQTT_PORT, ESP.getFreeHeap());
    if (strstr(MQTT_HOST, "://") || strchr(MQTT_HOST, ':') || strchr(MQTT_HOST, '/'))
        LOG_E(TAG, "MQTT_HOST must be a host name only, without mqtts://, port or path");

    char tlsError[96];
    if (tlsClient.getLastSSLError(tlsError, sizeof(tlsError)))
        LOG_W(TAG, "TLS: %s", tlsError);

    IPAddress ip;
    if (!WiFi.hostByName(MQTT_HOST, ip)) {
        LOG_E(TAG, "DNS lookup failed - is MQTT_HOST spelled correctly?");
        return;
    }
    LOG_W(TAG, "DNS ok: %s", ip.toString().c_str());

    WiFiClient probe;
    if (!probe.connect(ip, MQTT_PORT)) {
        LOG_E(TAG, "port unreachable - deployment stopped, wrong port or blocked by the network");
    } else {
        probe.stop();
        LOG_E(TAG, "port reachable, but the TLS handshake fails (certificate or memory)");
    }
}

/**
 * @brief Connect to the broker if needed.
 *
 * A failed attempt can block for several seconds (DNS, TCP, TLS handshake),
 * during which the lamp neither animates nor reacts to touch. So the pause
 * after a failed attempt starts at MQTT_RETRY_MS and doubles each time, up to
 * MQTT_RETRY_MAX_MS. It starts over when Wi-Fi comes back.
 *
 * On success, subscribes to all topics and announces "online". The last
 * will makes the broker announce "offline" when this lamp disappears.
 */
void connect()
{
    static uint32_t lastAttempt = 0;             /* end of the last attempt */
    static uint32_t pause = 0;                   /* wait this long after it; 0 = try at once */
    static uint32_t retryDelay = MQTT_RETRY_MS;  /* pause after the next failure */

    if (WiFi.status() != WL_CONNECTED) {
        pause = 0;
        retryDelay = MQTT_RETRY_MS;
        return;
    }
    if (mqtt.connected() || !clock_time::isValid())
        return;
    if (millis() - lastAttempt < pause)
        return;

    String clientId = String("flamp-") + ownId;
    LOG_I(TAG, "connecting to %s:%d", MQTT_HOST, MQTT_PORT);

    /* Last will: the broker announces "offline" when this lamp disappears. */
    if (mqtt.connect(clientId.c_str(), MQTT_USER, MQTT_PASS,
                     topicOwnStatus.c_str(), 1, true, "offline")) {
        LOG_I(TAG, "connected as %s, group \"%s\"", clientId.c_str(), LAMP_GROUP);
        fatalError = false;
        /* Keep a pause here too, in case the broker drops the connection right away. */
        lastAttempt = millis();
        pause = MQTT_RETRY_MS;
        retryDelay = MQTT_RETRY_MS;
        mqtt.subscribe(topicCommand.c_str(), 1);
        mqtt.subscribe(topicAck.c_str(), 1);
        mqtt.subscribe((topicStatusPrefix + "+").c_str(), 1);
        mqtt.publish(topicOwnStatus.c_str(), "online", true);
        return;
    }

    pause = retryDelay;
    retryDelay = min(retryDelay * 2, (uint32_t)MQTT_RETRY_MAX_MS);

    int state = mqtt.state();
    int tlsError = tlsClient.getLastSSLError();
    /* States 1..5: broker refused (e.g. credentials); TLS errors 33..63: certificate. */
    fatalError = (state >= 1 && state <= 5) || (tlsError >= 33 && tlsError <= 63);
    if (fatalError)
        LOG_E(TAG, "connection refused, state=%d tls=%d - check credentials/certificate, retry in %lu s",
              state, tlsError, (unsigned long)(pause / 1000));
    else
        LOG_W(TAG, "connection failed, state=%d tls=%d, retry in %lu s",
              state, tlsError, (unsigned long)(pause / 1000));
    if (state == MQTT_CONNECTION_TIMEOUT || state == MQTT_CONNECT_FAILED)
        diagnoseConnection();
    /* Count the pause from here: the attempt itself may have taken longer than the pause. */
    lastAttempt = millis();
}

}  /* namespace */

namespace mqtt_link {

void begin(const char *deviceId, const Handlers &h)
{
    handlers = h;
    ownId = deviceId;

    String base = String(MQTT_TOPIC_ROOT "/") + LAMP_GROUP + "/";
    topicCommand = base + "cmd";
    topicAck = base + "ack";
    topicStatusPrefix = base + "status/";
    topicOwnStatus = topicStatusPrefix + ownId;

    tlsClient.setTrustAnchors(&trustAnchors);
    mqtt.setServer(MQTT_HOST, MQTT_PORT);
    mqtt.setCallback(onMessage);
    mqtt.setKeepAlive(MQTT_KEEPALIVE_S);
    mqtt.setSocketTimeout(SOCKET_TIMEOUT_S);
}

void loop()
{
    connect();
    mqtt.loop();

    static bool wasConnected = false;
    if (wasConnected && !mqtt.connected())
        LOG_W(TAG, "connection lost (state=%d)", mqtt.state());
    wasConnected = mqtt.connected();

    if (awaitingAck && millis() - sentAt > ACK_TIMEOUT_MS) {
        LOG_W(TAG, "no acknowledgement within %u ms - not delivered", ACK_TIMEOUT_MS);
        awaitingAck = false;
        handlers.notDelivered();
    }
}

bool isConnected()
{
    return mqtt.connected();
}

bool hasFatalError()
{
    return fatalError;
}

void sendColor(uint16_t hue)
{
    char value[8];
    snprintf(value, sizeof(value), "%u", hue);
    publishCommand(value);
}

void sendOff()
{
    publishCommand("off");
}

}  /* namespace mqtt_link */
