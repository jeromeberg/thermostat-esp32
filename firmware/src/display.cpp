#include <Wire.h>
#include <Adafruit_SSD1306.h>
#include "thermostat.h"

static Adafruit_SSD1306 display(128, 64, &Wire, -1);

struct Button {
    uint8_t pin;
    bool lastReading;
    bool stableState;
    unsigned long changedAt;
};

static Button downButton = {BUTTON_DOWN_PIN, HIGH, HIGH, 0};
static Button upButton = {BUTTON_UP_PIN, HIGH, HIGH, 0};

static bool wasPressed(Button &button) {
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

void setupDisplay() {
    pinMode(BUTTON_DOWN_PIN, INPUT_PULLUP);
    pinMode(BUTTON_OK_PIN, INPUT_PULLUP);
    pinMode(BUTTON_UP_PIN, INPUT_PULLUP);
    Wire.begin(OLED_SDA_PIN, OLED_SCL_PIN);

    if (!display.begin(SSD1306_SWITCHCAPVCC, OLED_ADDRESS)) {
        while (true) {
            delay(1000);
        }
    }

    display.setTextColor(SSD1306_WHITE);
    updateDisplay();
}

bool updateButtons() {
    bool downPressed = wasPressed(downButton);
    bool upPressed = wasPressed(upButton);
    float previousTarget = targetTemperature;

    if (downPressed && !upPressed) {
        targetTemperature = max(TARGET_TEMPERATURE_MIN,
                                targetTemperature - TARGET_TEMPERATURE_STEP);
    } else if (upPressed && !downPressed) {
        targetTemperature = min(TARGET_TEMPERATURE_MAX,
                                targetTemperature + TARGET_TEMPERATURE_STEP);
    }

    return targetTemperature != previousTarget;
}

void updateDisplay() {
    display.clearDisplay();
    display.setTextSize(1);
    display.setCursor(0, 0);
    display.print("Target temperature");
    display.setTextSize(2);
    display.setCursor(0, 12);
    display.print(targetTemperature, 1);
    display.print(" C");
    display.setTextSize(1);
    display.setCursor(0, 38);

    if (isnan(temperature) || isnan(humidity)) {
        display.print("Sensor unavailable");
    } else {
        display.print("Temp: ");
        display.print(temperature, 1);
        display.print(" C");
        display.setCursor(0, 52);
        display.print("Humidity: ");
        display.print(humidity, 1);
        display.print(" %");
    }

    display.display();
}
