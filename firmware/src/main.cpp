#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_SSD1306.h>
#include <DHT.h>

constexpr uint8_t OLED_SDA_PIN = 21;
constexpr uint8_t OLED_SCL_PIN = 22;
constexpr uint8_t OLED_ADDRESS = 0x3C;
constexpr uint8_t DHT_PIN = 27;
constexpr unsigned long READ_INTERVAL_MS = 2000;

Adafruit_SSD1306 display(128, 64, &Wire, -1);
DHT sensor(DHT_PIN, DHT22);

void setup() {
    sensor.begin();
    Wire.begin(OLED_SDA_PIN, OLED_SCL_PIN);

    if (!display.begin(SSD1306_SWITCHCAPVCC, OLED_ADDRESS)) {
        while (true) {
            delay(1000);
        }
    }

    display.clearDisplay();
    display.setTextColor(SSD1306_WHITE);
    display.setTextSize(1);
    display.setCursor(0, 0);
    display.print("Reading sensor...");
    display.display();
}

void loop() {
    delay(READ_INTERVAL_MS);

    float temperature = sensor.readTemperature();
    float humidity = sensor.readHumidity();

    display.clearDisplay();
    display.setTextSize(1);
    display.setCursor(0, 0);

    if (isnan(temperature) || isnan(humidity)) {
        display.print("Sensor read failed");
    } else {
        display.print("Temperature");
        display.setTextSize(2);
        display.setCursor(0, 12);
        display.print(temperature, 1);
        display.print(" C");
        display.setTextSize(1);
        display.setCursor(0, 34);
        display.print("Humidity");
        display.setTextSize(2);
        display.setCursor(0, 46);
        display.print(humidity, 1);
        display.print(" %");
    }

    display.display();
}
