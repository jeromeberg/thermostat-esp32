#include "sensor.h"

#include <Arduino.h>
#include <DHT.h>

static constexpr uint8_t DHT_PIN = 27;
static constexpr unsigned long READ_INTERVAL_MS = 2000;
static constexpr uint8_t MAX_FAILED_READS = 3;

static DHT sensor(DHT_PIN, DHT22);
static SensorReading reading = {NAN, NAN, false};
static unsigned long lastReadAt = 0;
static uint8_t failedReads = 0;

void setupSensor() {
    sensor.begin();
    // The DHT22 needs one sampling period after power-up before the first read.
    lastReadAt = millis();
}

static void recordSuccess(float temperature, float humidity) {
    reading.temperature = temperature;
    reading.humidity = humidity;
    reading.ok = true;
    failedReads = 0;
}

static void recordFailure() {
    if (failedReads < MAX_FAILED_READS) {
        failedReads++;
    }
    if (failedReads >= MAX_FAILED_READS) {
        reading.ok = false;
    }
}

bool pollSensor(SensorReading& out) {
    unsigned long now = millis();
    if (now - lastReadAt < READ_INTERVAL_MS) {
        return false;
    }

    lastReadAt = now;
    float temperature = sensor.readTemperature();
    float humidity = sensor.readHumidity();

    if (isnan(temperature) || isnan(humidity)) {
        recordFailure();
    } else {
        recordSuccess(temperature, humidity);
    }
    out = reading;
    return true;
}
