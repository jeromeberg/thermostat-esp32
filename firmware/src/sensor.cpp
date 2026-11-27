#include <DHT.h>
#include "thermostat.h"

float temperature = NAN;
float humidity = NAN;

static DHT sensor(DHT_PIN, DHT22);
static unsigned long lastReadAt = 0;

void setupSensor() {
    sensor.begin();
    lastReadAt = millis();
}

bool updateSensor() {
    unsigned long now = millis();
    if (now - lastReadAt < READ_INTERVAL_MS) {
        return false;
    }

    lastReadAt = now;
    temperature = sensor.readTemperature();
    humidity = sensor.readHumidity();
    return true;
}
