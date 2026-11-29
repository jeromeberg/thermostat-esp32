#include "relay.h"

#include <Arduino.h>

#include "thermostat.h"

// HIGH = closes boiler contact
static constexpr uint8_t RELAY_PIN = 33;

static bool relayOn = false;
static bool hasSwitched = false;
static unsigned long switchedAt = 0;

void setupRelay() {
    digitalWrite(RELAY_PIN, LOW);
    pinMode(RELAY_PIN, OUTPUT);
}

bool updateRelay(bool demand) {
    bool next = demand;
    // TODO: minimum cycle protection
    // uint32_t heldForMs = hasSwitched ? millis() - switchedAt : MIN_RELAY_CYCLE_MS;
    // next = computeRelay(relayOn, demand, heldForMs);
    if (next != relayOn) {
        relayOn = next;
        hasSwitched = true;
        switchedAt = millis();
        digitalWrite(RELAY_PIN, relayOn ? HIGH : LOW);
    }
    return relayOn;
}
