#include "thermostat.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static const char* DEFAULT_DEVICE_NAME = "thermostat";

Settings defaultSettings() {
    Settings settings = {};
    settings.mode = Mode::Auto;
    settings.manualTempX10 = 190;
    settings.awayTempX10 = 160;
    settings.frostTempX10 = 70;
    settings.hysteresisX10 = 3;
    settings.sensorOffsetX10 = 0;
    settings.minTempX10 = 50;
    settings.maxTempX10 = 280;
    snprintf(settings.deviceName, sizeof(settings.deviceName), "%s",
             DEFAULT_DEVICE_NAME);
    return settings;
}

bool isValidMode(uint8_t value) { return value < MODE_COUNT; }

static bool isHostnameChar(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c == '-';
}

bool isValidHostname(const char* name) {
    if (name == nullptr) {
        return false;
    }

    size_t length = strnlen(name, DEVICE_NAME_SIZE);
    if (length == 0 || length >= DEVICE_NAME_SIZE) {
        return false;
    }
    if (name[0] == '-' || name[length - 1] == '-') {
        return false;
    }

    for (size_t i = 0; i < length; i++) {
        if (!isHostnameChar(name[i])) {
            return false;
        }
    }
    return true;
}

static bool isWithinBounds(int16_t tempX10, const Settings& settings) {
    return tempX10 >= settings.minTempX10 && tempX10 <= settings.maxTempX10;
}

const char* settingsError(const Settings& settings) {
    if (!isValidMode(static_cast<uint8_t>(settings.mode))) {
        return "invalid mode";
    }
    if (settings.minTempX10 >= settings.maxTempX10) {
        return "minTempX10 must be lower than maxTempX10";
    }
    if (!isWithinBounds(settings.manualTempX10, settings)) {
        return "manualTempX10 must be between min and max";
    }
    if (!isWithinBounds(settings.awayTempX10, settings)) {
        return "awayTempX10 must be between min and max";
    }
    if (!isWithinBounds(settings.frostTempX10, settings)) {
        return "frostTempX10 must be between min and max";
    }
    if (settings.hysteresisX10 < 0) {
        return "hysteresisX10 must not be negative";
    }
    if (!isValidHostname(settings.deviceName)) {
        return "deviceName must be 1-31 letters, digits or hyphens, "
               "not starting or ending with a hyphen";
    }
    return nullptr;
}

bool isValidSettings(const Settings& settings) {
    return settingsError(settings) == nullptr;
}

static const char* const MODE_NAMES[MODE_COUNT] = {"off", "auto", "manual",
                                                   "away"};

const char* modeName(Mode mode) {
    uint8_t index = static_cast<uint8_t>(mode);
    return isValidMode(index) ? MODE_NAMES[index] : "";
}

bool parseMode(const char* name, Mode& mode) {
    if (name == nullptr) {
        return false;
    }

    for (uint8_t i = 0; i < MODE_COUNT; i++) {
        if (strcmp(name, MODE_NAMES[i]) == 0) {
            mode = static_cast<Mode>(i);
            return true;
        }
    }
    return false;
}

int16_t roundToStep(int16_t tempX10) {
    int half = TEMP_STEP_X10 / 2;
    if (tempX10 < 0) {
        return -static_cast<int16_t>((-tempX10 + half) / TEMP_STEP_X10 *
                                     TEMP_STEP_X10);
    }
    return static_cast<int16_t>((tempX10 + half) / TEMP_STEP_X10 *
                                TEMP_STEP_X10);
}

int16_t clampTarget(int16_t tempX10, const Settings& settings) {
    if (tempX10 < settings.minTempX10) {
        return settings.minTempX10;
    }
    if (tempX10 > settings.maxTempX10) {
        return settings.maxTempX10;
    }
    return tempX10;
}

int16_t normalizeTarget(int16_t tempX10, const Settings& settings) {
    return clampTarget(roundToStep(tempX10), settings);
}

int16_t toX10(float temp) {
    return static_cast<int16_t>(lroundf(temp * 10.0f));
}

bool isScheduleAvailable(const Thermostat& thermostat) {
    return thermostat.state.timeValid && !isScheduleEmpty(thermostat.schedule);
}

static int16_t autoTarget(const Thermostat& thermostat, const LocalTime& now) {
    if (!isScheduleAvailable(thermostat)) {
        return thermostat.settings.frostTempX10;
    }
    if (thermostat.state.overrideActive) {
        return thermostat.state.overrideTempX10;
    }

    // The schedule is validated on load and on every write, so presetId is in
    // range.
    const Slot* slot =
        findActiveSlot(thermostat.schedule, now.weekday, now.minute);
    return thermostat.schedule.presets[slot->presetId].tempX10;
}

static int16_t modeTarget(const Thermostat& thermostat, const LocalTime& now) {
    const Settings& settings = thermostat.settings;
    switch (settings.mode) {
        case Mode::Manual:
            return settings.manualTempX10;
        case Mode::Away:
            return settings.awayTempX10;
        case Mode::Auto:
            return autoTarget(thermostat, now);
        case Mode::Off:
            return settings.frostTempX10;
    }
    return settings.frostTempX10;
}

int16_t computeTarget(const Thermostat& thermostat, const LocalTime& now) {
    return clampTarget(modeTarget(thermostat, now), thermostat.settings);
}

bool computeRelay(bool relayOn, bool demand, uint32_t heldForMs) {
    if (demand == relayOn || heldForMs < MIN_RELAY_CYCLE_MS) {
        return relayOn;
    }
    return demand;
}

bool computeHeating(bool wasHeating, bool sensorOk, int16_t currentX10,
                    int16_t targetX10, int16_t hysteresisX10) {
    if (!sensorOk) {
        return false;
    }
    if (currentX10 <= targetX10 - hysteresisX10) {
        return true;
    }
    if (currentX10 >= targetX10 + hysteresisX10) {
        return false;
    }
    return wasHeating;
}

uint8_t computeErrors(const Thermostat& thermostat) {
    uint8_t errors = 0;
    bool inAuto = thermostat.settings.mode == Mode::Auto;
    if (inAuto && !thermostat.state.timeValid) {
        errors |= ERROR_NO_TIME;
    }
    if (inAuto && isScheduleEmpty(thermostat.schedule)) {
        errors |= ERROR_SCHEDULE_EMPTY;
    }
    if (!thermostat.state.sensorOk) {
        errors |= ERROR_SENSOR;
    }
    return errors;
}

void applySensorReading(Thermostat& thermostat, const SensorReading& reading) {
    RuntimeState& state = thermostat.state;
    state.sensorOk = reading.ok;
    // The values are NaN until the first good read.
    if (!reading.ok) {
        return;
    }
    state.currentTempX10 = static_cast<int16_t>(
        toX10(reading.temperature) + thermostat.settings.sensorOffsetX10);
    state.humidity = static_cast<uint8_t>(lroundf(reading.humidity));
}

static void clearOverride(RuntimeState& state) {
    state.overrideActive = false;
    state.overrideTempX10 = 0;
    state.overrideUntil = 0;
}

static void expireOverride(Thermostat& thermostat, const LocalTime& now) {
    RuntimeState& state = thermostat.state;
    if (state.overrideActive && state.timeValid &&
        now.unix >= state.overrideUntil) {
        clearOverride(state);
    }
}

void refreshState(Thermostat& thermostat, const LocalTime& now) {
    expireOverride(thermostat, now);

    RuntimeState& state = thermostat.state;
    state.effectiveTargetX10 = computeTarget(thermostat, now);
    state.heating = computeHeating(
        state.heating, state.sensorOk, state.currentTempX10,
        state.effectiveTargetX10, thermostat.settings.hysteresisX10);
}

static void startOverride(Thermostat& thermostat, const LocalTime& now,
                          int16_t tempX10) {
    RuntimeState& state = thermostat.state;
    state.overrideActive = true;
    state.overrideTempX10 = tempX10;
    state.overrideUntil = nextSlotStart(thermostat.schedule, now);
}

static TargetResult setAutoTarget(Thermostat& thermostat, const LocalTime& now,
                                  int16_t targetX10) {
    if (!isScheduleAvailable(thermostat)) {
        return TargetResult::Rejected;
    }
    startOverride(thermostat, now,
                  normalizeTarget(targetX10, thermostat.settings));
    return TargetResult::Override;
}

TargetResult stepTarget(Thermostat& thermostat, const LocalTime& now,
                        int direction) {
    int16_t previous = computeTarget(thermostat, now);
    int16_t stepped =
        static_cast<int16_t>(previous + direction * TEMP_STEP_X10);
    if (normalizeTarget(stepped, thermostat.settings) == previous) {
        return TargetResult::Rejected;
    }
    return setTarget(thermostat, now, stepped);
}

TargetResult setTarget(Thermostat& thermostat, const LocalTime& now,
                       int16_t targetX10) {
    Settings& settings = thermostat.settings;
    switch (settings.mode) {
        case Mode::Manual:
            settings.manualTempX10 = normalizeTarget(targetX10, settings);
            return TargetResult::SettingChanged;
        case Mode::Auto:
            return setAutoTarget(thermostat, now, targetX10);
        case Mode::Off:
        case Mode::Away:
            return TargetResult::Rejected;
    }
    return TargetResult::Rejected;
}

bool setMode(Thermostat& thermostat, Mode mode) {
    if (thermostat.settings.mode == mode) {
        return false;
    }

    thermostat.settings.mode = mode;
    clearOverride(thermostat.state);
    return true;
}

void onScheduleChanged(Thermostat& thermostat, const LocalTime& now) {
    RuntimeState& state = thermostat.state;
    if (!state.overrideActive) {
        return;
    }
    if (!isScheduleAvailable(thermostat)) {
        clearOverride(state);
        return;
    }
    state.overrideUntil = nextSlotStart(thermostat.schedule, now);
}

bool clampPresets(Schedule& schedule, const Settings& settings) {
    bool changed = false;
    for (Preset& preset : schedule.presets) {
        int16_t clamped = clampTarget(preset.tempX10, settings);
        changed = changed || clamped != preset.tempX10;
        preset.tempX10 = clamped;
    }
    return changed;
}

const char* haHvacMode(Mode mode) {
    switch (mode) {
        case Mode::Off:
            return "off";
        case Mode::Auto:
            return "auto";
        case Mode::Manual:
        case Mode::Away:
            return "heat";
    }
    return "off";
}

const char* haPreset(Mode mode) { return mode == Mode::Away ? "away" : "none"; }

bool modeFromHaHvac(const char* name, Mode& mode) {
    if (name == nullptr) {
        return false;
    }
    if (strcmp(name, "off") == 0) {
        mode = Mode::Off;
    } else if (strcmp(name, "auto") == 0) {
        mode = Mode::Auto;
    } else if (strcmp(name, "heat") == 0) {
        mode = Mode::Manual;
    } else {
        return false;
    }
    return true;
}

bool modeFromHaPreset(Mode current, const char* name, Mode& mode) {
    if (name == nullptr) {
        return false;
    }
    if (strcmp(name, "away") == 0) {
        mode = Mode::Away;
    } else if (strcmp(name, "none") == 0) {
        mode = current == Mode::Away ? Mode::Auto : current;
    } else {
        return false;
    }
    return true;
}
