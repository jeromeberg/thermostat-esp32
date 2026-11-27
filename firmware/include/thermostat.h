#pragma once

#include <Arduino.h>

constexpr uint8_t OLED_SDA_PIN = 21;
constexpr uint8_t OLED_SCL_PIN = 22;
constexpr uint8_t OLED_ADDRESS = 0x3C;
constexpr uint8_t DHT_PIN = 27;
constexpr uint8_t BUTTON_DOWN_PIN = 25;
constexpr uint8_t BUTTON_OK_PIN = 26;
constexpr uint8_t BUTTON_UP_PIN = 32;
constexpr unsigned long READ_INTERVAL_MS = 2000;
constexpr unsigned long BUTTON_DEBOUNCE_MS = 30;
constexpr float TARGET_TEMPERATURE_MIN = 5.0f;
constexpr float TARGET_TEMPERATURE_MAX = 35.0f;
constexpr float TARGET_TEMPERATURE_STEP = 0.5f;

extern float temperature;
extern float humidity;
extern float targetTemperature;

void setupSensor();
bool updateSensor();
void setupDisplay();
void updateDisplay();
bool updateButtons();
