#pragma once

#include "thermostat.h"

Settings loadSettings();

void markSettingsChanged();
void saveSettingsIfDue(const Settings& settings);

/* SCHEDULE */

Schedule loadSchedule();
void markScheduleChanged();
void saveScheduleIfDue(const Schedule& schedule);

/* WIFI */

constexpr uint8_t WIFI_SSID_SIZE = 33;
constexpr uint8_t WIFI_PASS_SIZE = 65;

struct WifiCredentials {
    char ssid[WIFI_SSID_SIZE];
    char pass[WIFI_PASS_SIZE];
};

bool loadWifiCredentials(WifiCredentials& credentials);
void saveWifiCredentials(const WifiCredentials& credentials);

/* MQTT */

constexpr uint8_t MQTT_HOST_SIZE = 64;
constexpr uint8_t MQTT_USER_SIZE = 33;
constexpr uint8_t MQTT_PASS_SIZE = 65;
constexpr uint16_t MQTT_DEFAULT_PORT = 1883;

/** An empty host disables MQTT. */
struct MqttConfig {
    char host[MQTT_HOST_SIZE];
    uint16_t port;
    char user[MQTT_USER_SIZE];
    char pass[MQTT_PASS_SIZE];
};

MqttConfig loadMqttConfig();
void saveMqttConfig(const MqttConfig& config);
