#include "buttons.h"

#include <Arduino.h>

static constexpr uint8_t BUTTON_OK_PIN = 26;
static constexpr uint8_t BUTTON_DOWN_PIN = 25;
static constexpr uint8_t BUTTON_UP_PIN = 32;
static constexpr unsigned long BUTTON_DEBOUNCE_MS = 30;

struct Button {
    uint8_t pin;
    bool lastReading;
    bool stableState;
    unsigned long changedAt;
};

static Button okButton = {BUTTON_OK_PIN, HIGH, HIGH, 0};
static Button downButton = {BUTTON_DOWN_PIN, HIGH, HIGH, 0};
static Button upButton = {BUTTON_UP_PIN, HIGH, HIGH, 0};

void setupButtons() {
    pinMode(BUTTON_OK_PIN, INPUT_PULLUP);
    pinMode(BUTTON_DOWN_PIN, INPUT_PULLUP);
    pinMode(BUTTON_UP_PIN, INPUT_PULLUP);
}

/** True once per debounced press (HIGH to LOW). */
static bool wasPressed(Button& button) {
    bool reading = digitalRead(button.pin);
    unsigned long now = millis();

    if (reading != button.lastReading) {
        button.lastReading = reading;
        button.changedAt = now;
    }

    if (now - button.changedAt < BUTTON_DEBOUNCE_MS ||
        reading == button.stableState) {
        return false;
    }

    button.stableState = reading;
    return reading == LOW;
}

ButtonEvent pollButtons() {
    bool ok = wasPressed(okButton);
    bool down = wasPressed(downButton);
    bool up = wasPressed(upButton);

    if (ok) {
        return ButtonEvent::Ok;
    }
    if (up && !down) {
        return ButtonEvent::Up;
    }
    if (down && !up) {
        return ButtonEvent::Down;
    }
    return ButtonEvent::None;
}
