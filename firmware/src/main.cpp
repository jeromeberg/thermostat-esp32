#include "thermostat.h"

float targetTemperature = 20.0f;

void setup() {
    setupSensor();
    setupDisplay();
}

void loop() {
    bool sensorUpdated = updateSensor();
    bool targetUpdated = updateButtons();

    if (sensorUpdated || targetUpdated) {
        updateDisplay();
    }

    delay(1);
}
