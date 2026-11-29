#pragma once

struct SensorReading {
    float temperature;
    float humidity;
    bool ok;
};

void setupSensor();

/** 
 * Reads the DHT22 at most every 2 s; returns true and fills out if a read was
 * attempted. A failed read keeps the last good values; ok turns false after 3
 * in a row.
 */
bool pollSensor(SensorReading& out);
