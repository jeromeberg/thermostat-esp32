#pragma once

#include "network.h"
#include "thermostat.h"

enum class UiAction : uint8_t { None, Redraw, EnterSetup, CancelSetup };

struct InputResult {
    UiAction action;
    bool settingsChanged;
};

void setupDisplay();

InputResult handleButtons(Thermostat& thermostat, const LocalTime& now,
                          NetworkState network);

void renderDisplay(const Thermostat& thermostat, const LocalTime& now,
                   NetworkState network);
