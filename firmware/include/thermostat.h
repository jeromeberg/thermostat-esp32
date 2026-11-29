#pragma once

#include <stdint.h>

#include "schedule.h"
#include "sensor.h"

// Temperatures are stored x10 as int: 20.5 C is 205.
constexpr int16_t TEMP_STEP_X10 = 5;
constexpr uint8_t DEVICE_NAME_SIZE = 32;
constexpr uint8_t MODE_COUNT = 4;
constexpr uint32_t MIN_RELAY_CYCLE_MS = 3UL * 60 * 1000; // protection
constexpr uint8_t ERROR_NO_TIME = 1 << 0;
constexpr uint8_t ERROR_SCHEDULE_EMPTY = 1 << 1;
constexpr uint8_t ERROR_SENSOR = 1 << 2;

enum class Mode : uint8_t { Off, Auto, Manual, Away };

struct Settings {
    Mode mode;
    int16_t manualTempX10;
    int16_t awayTempX10;
    int16_t frostTempX10;
    int16_t hysteresisX10;
    int16_t sensorOffsetX10;
    int16_t minTempX10;
    int16_t maxTempX10;
    char deviceName[DEVICE_NAME_SIZE];
};
struct RuntimeState {
    int16_t currentTempX10;
    uint8_t humidity;
    bool sensorOk;
    int16_t effectiveTargetX10;
    bool overrideActive;
    int16_t overrideTempX10;
    uint32_t overrideUntil;
    /** Heating demand from the hysteresis; the relay may lag it. */
    bool heating;
    bool relayOn;
    bool timeValid;
    uint32_t configVersion;
};

struct Thermostat {
    Settings settings;
    Schedule schedule;
    RuntimeState state;
};

enum class TargetResult : uint8_t { Rejected, Override, SettingChanged };

/* DEFAULTS */

Settings defaultSettings();

/* VALIDATION */

bool isValidMode(uint8_t value);

/** 1-31 letters, digits or hyphens, not starting or ending with a hyphen. */
bool isValidHostname(const char* name);

const char* settingsError(const Settings& settings);
bool isValidSettings(const Settings& settings);

const char* modeName(Mode mode);
bool parseMode(const char* name, Mode& mode);

/* TEMPERATURES */

int16_t roundToStep(int16_t tempX10);
int16_t clampTarget(int16_t tempX10, const Settings& settings);

/** Round to nearest 0.5 C, then clamp to min/max. */
int16_t normalizeTarget(int16_t tempX10, const Settings& settings);

int16_t toX10(float temp);

/* CONTROL */

bool isScheduleAvailable(const Thermostat& thermostat);
int16_t computeTarget(const Thermostat& thermostat, const LocalTime& now);
/** Keeps the relay as it is until it has held that state for MIN_RELAY_CYCLE_MS. */
bool computeRelay(bool relayOn, bool demand, uint32_t heldForMs);
bool computeHeating(bool wasHeating, bool sensorOk, int16_t currentX10,
                    int16_t targetX10, int16_t hysteresisX10);
uint8_t computeErrors(const Thermostat& thermostat);

/** Applies sensor offset. A failed reading only clears sensorOk. */
void applySensorReading(Thermostat& thermostat, const SensorReading& reading);

/** Expires override if due, then recomputes target and heating demand. */
void refreshState(Thermostat& thermostat, const LocalTime& now);

TargetResult stepTarget(Thermostat& thermostat, const LocalTime& now,
                        int direction);


TargetResult setTarget(Thermostat& thermostat, const LocalTime& now,
                       int16_t targetX10);

bool setMode(Thermostat& thermostat, Mode mode);

void onScheduleChanged(Thermostat& thermostat, const LocalTime& now);

bool clampPresets(Schedule& schedule, const Settings& settings);

/* HOME ASSISTANT */

/** "off", "auto" or "heat". Manual and Away both report "heat". */
const char* haHvacMode(Mode mode);

/** "away" in Away, "none" otherwise. */
const char* haPreset(Mode mode);

/** false for an unknown name. */
bool modeFromHaHvac(const char* name, Mode& mode);

/** Preset "none" leaves Away for Auto and keeps any other mode. */
bool modeFromHaPreset(Mode current, const char* name, Mode& mode);
