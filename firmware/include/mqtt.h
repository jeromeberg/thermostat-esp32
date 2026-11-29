#pragma once

#include <stdint.h>

#include "settings.h"
#include "thermostat.h"

enum class MqttStatus : uint8_t { Disabled, Connecting, Connected };

void setupMqtt(Thermostat& thermostat);

/** Applies commands received from the broker and publishes changes. */
void updateMqtt();

const MqttConfig& mqttConfig();

/** Saves the config and reconnects with it. */
void setMqttConfig(const MqttConfig& config);

MqttStatus mqttStatus();
const char* mqttStatusName(MqttStatus status);
