#include <Arduino.h>

#include "buttons.h"
#include "display.h"
#include "mqtt.h"
#include "network.h"
#include "relay.h"
#include "sensor.h"
#include "settings.h"
#include "thermostat.h"
#include "web.h"

static constexpr unsigned long REDRAW_INTERVAL_MS = 1000;

static Thermostat thermostat;
static unsigned long lastRedrawAt = 0;
static NetworkState lastNetwork = NetworkState::Connecting;

/** True if a read happened. */
static bool updateSensor() {
    SensorReading reading;
    if (!pollSensor(reading)) {
        return false;
    }

    applySensorReading(thermostat, reading);
    return true;
}

/** True if the screen needs a redraw. */
static bool updateButtons(const LocalTime& now) {
    InputResult result = handleButtons(thermostat, now, networkState());
    if (result.settingsChanged) {
        markSettingsChanged();
    }

    switch (result.action) {
        case UiAction::EnterSetup:
            enterSetupMode();
            return true;
        case UiAction::CancelSetup:
            cancelSetupMode();
            return false;
        case UiAction::Redraw:
            return true;
        case UiAction::None:
            return false;
    }
    return false;
}

/** True if the network state changed. */
static bool updateConnectivity() {
    updateNetwork();
    updateWeb();
    updateMqtt();
    thermostat.state.timeValid = isTimeValid();

    NetworkState network = networkState();
    bool changed = network != lastNetwork;
    lastNetwork = network;
    return changed;
}

static void redraw(const LocalTime& now) {
    renderDisplay(thermostat, now, networkState());
    lastRedrawAt = millis();
}

static bool isRedrawDue() {
    return millis() - lastRedrawAt >= REDRAW_INTERVAL_MS;
}

static void saveIfDue() {
    saveSettingsIfDue(thermostat.settings);
    saveScheduleIfDue(thermostat.schedule);
}

void setup() {
    setupRelay();
    thermostat.settings = loadSettings();
    thermostat.schedule = loadSchedule();
    setupSensor();
    setupButtons();
    setupDisplay();

    setupNetwork(thermostat.settings.deviceName);
    startWebServer(thermostat);
    setupMqtt(thermostat);
    lastNetwork = networkState();
    LocalTime now = localTimeNow();
    refreshState(thermostat, now);
    redraw(now);
}

void loop() {
    bool networkChanged = updateConnectivity();
    bool sensorUpdated = updateSensor();
    LocalTime now = localTimeNow();
    bool screenChanged = updateButtons(now);
    refreshState(thermostat, now);
    thermostat.state.relayOn = updateRelay(thermostat.state.heating);

    if (networkChanged || sensorUpdated || screenChanged || isRedrawDue()) {
        redraw(now);
    }

    saveIfDue();
}
