#pragma once

#include <stdint.h>

#include "schedule.h"

constexpr uint16_t HTTP_PORT = 80;

enum class NetworkState : uint8_t { Connecting, Connected, Unreachable, Setup };

void setupNetwork(const char* hostname);

void updateNetwork();

NetworkState networkState();
bool inSetupMode();

void setNetworkHostname(const char* name);

/* TIME */

bool isTimeValid();
LocalTime localTimeNow();

/* SETUP */

enum class SetupStatus : uint8_t { Idle, Connecting, Failed, Connected };

void enterSetupMode();
void cancelSetupMode();
bool startSetupConnection(const char* ssid, const char* pass);
SetupStatus setupStatus();
const char* setupError();
const char* setupQrText();
