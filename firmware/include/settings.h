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
