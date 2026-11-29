#include "display.h"

#include <Adafruit_SSD1306.h>
#include <Arduino.h>
#include <Wire.h>
#include <qrcode.h>

#include "buttons.h"

static constexpr uint8_t OLED_SDA_PIN = 21;
static constexpr uint8_t OLED_SCL_PIN = 22;
static constexpr uint8_t OLED_ADDRESS = 0x3C;
static constexpr uint32_t I2C_CLOCK_HZ = 400000;
static constexpr int16_t SCREEN_WIDTH = 128;
static constexpr int16_t SCREEN_HEIGHT = 64;
static constexpr uint8_t CHAR_WIDTH = 6;
static constexpr uint8_t LINE_CHARS = SCREEN_WIDTH / CHAR_WIDTH;
static constexpr int16_t ERROR_TEXT_Y = 38;
static constexpr int16_t BOTTOM_LINE_Y = SCREEN_HEIGHT - 8;

static constexpr unsigned long MENU_TIMEOUT_MS = 10000;
static constexpr int16_t MENU_FIRST_ROW_Y = 12;
static constexpr int16_t MENU_ROW_HEIGHT = 12;
static constexpr int16_t MENU_ROW_PITCH = 13;
static constexpr int16_t MENU_TEXT_INSET = 4;
static constexpr int16_t MENU_TEXT_OFFSET_Y = 2;
static constexpr uint8_t QR_VERSION = 3;
static constexpr uint8_t QR_SCALE = 2;

static constexpr uint8_t HEAT_ICON_SIZE = 16;
static const uint8_t HEAT_ICON[] PROGMEM = {
    0x01, 0x00, 0x03, 0x00, 0x03, 0x80, 0x07, 0x80, 0x0F, 0xC0, 0x0F,
    0xE0, 0x1F, 0xE0, 0x3F, 0xF0, 0x3E, 0xF0, 0x7C, 0x78, 0x78, 0x78,
    0x70, 0x38, 0x70, 0x38, 0x38, 0x70, 0x1C, 0xE0, 0x0F, 0xC0,
};

static Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);
static bool displayReady = false;

static bool menuOpen = false;
static Mode menuMode = Mode::Auto;
static unsigned long menuActivityAt = 0;

void setupDisplay() {
    Wire.begin(OLED_SDA_PIN, OLED_SCL_PIN);

    displayReady = display.begin(SSD1306_SWITCHCAPVCC, OLED_ADDRESS);
    if (!displayReady) {
        return;
    }

    // Full-frame redraws must stay short: the loop must not block.
    Wire.setClock(I2C_CLOCK_HZ);
    display.setTextColor(SSD1306_WHITE);
    display.setTextWrap(false);
}

static Mode cycleMode(Mode mode, int direction) {
    int index = (static_cast<int>(mode) + direction + MODE_COUNT) % MODE_COUNT;
    return static_cast<Mode>(index);
}

static void openMenu(const Settings& settings) {
    menuOpen = true;
    menuMode = settings.mode;
    menuActivityAt = millis();
}

static InputResult handleMainButton(ButtonEvent event, Thermostat& thermostat,
                                    const LocalTime& now,
                                    NetworkState network) {
    if (event == ButtonEvent::Ok && network == NetworkState::Unreachable) {
        return {UiAction::EnterSetup, false};
    }
    if (event == ButtonEvent::Ok) {
        openMenu(thermostat.settings);
        return {UiAction::Redraw, false};
    }

    int direction = event == ButtonEvent::Up ? 1 : -1;
    TargetResult result = stepTarget(thermostat, now, direction);
    if (result == TargetResult::Rejected) {
        return {UiAction::None, false};
    }
    return {UiAction::Redraw, result == TargetResult::SettingChanged};
}

static InputResult handleMenuButton(ButtonEvent event, Thermostat& thermostat) {
    menuActivityAt = millis();

    if (event == ButtonEvent::Ok) {
        menuOpen = false;
        return {UiAction::Redraw, setMode(thermostat, menuMode)};
    }

    int direction = event == ButtonEvent::Up ? 1 : -1;
    menuMode = cycleMode(menuMode, direction);
    return {UiAction::Redraw, false};
}

static InputResult handleSetupButton(ButtonEvent event) {
    UiAction action =
        event == ButtonEvent::Ok ? UiAction::CancelSetup : UiAction::None;
    return {action, false};
}

static bool closeIdleMenu() {
    if (!menuOpen || millis() - menuActivityAt < MENU_TIMEOUT_MS) {
        return false;
    }

    menuOpen = false;
    return true;
}

InputResult handleButtons(Thermostat& thermostat, const LocalTime& now,
                          NetworkState network) {
    if (network == NetworkState::Setup) {
        menuOpen = false;
    }

    bool menuClosed = closeIdleMenu();
    ButtonEvent event = pollButtons();

    if (event == ButtonEvent::None) {
        return {menuClosed ? UiAction::Redraw : UiAction::None, false};
    }
    if (network == NetworkState::Setup) {
        return handleSetupButton(event);
    }
    if (menuOpen) {
        return handleMenuButton(event, thermostat);
    }
    return handleMainButton(event, thermostat, now, network);
}

static const char* modeLabel(Mode mode) {
    switch (mode) {
        case Mode::Off:
            return "Off";
        case Mode::Auto:
            return "Schedule";
        case Mode::Manual:
            return "Manual";
        case Mode::Away:
            return "Away";
    }
    return "";
}

static const char* errorText(uint8_t errors, NetworkState network) {
    if (network == NetworkState::Unreachable) {
        return "click OK to setup wifi";
    }
    if (errors & ERROR_NO_TIME) {
        return "No time set";
    }
    if (errors & ERROR_SCHEDULE_EMPTY) {
        return "Schedule empty";
    }
    if (errors & ERROR_SENSOR) {
        return "Sensor error";
    }
    return nullptr;
}

static void formatClock(uint32_t when, const char* format, char* out,
                        size_t size) {
    time_t t = when;
    struct tm local;
    localtime_r(&t, &local);
    strftime(out, size, format, &local);
}

/** Writes an empty string when there is nothing to show. */
static void formatStatus(const Thermostat& thermostat, const LocalTime& now,
                         char* out, size_t size) {
    const RuntimeState& state = thermostat.state;
    out[0] = '\0';

    if (state.overrideActive) {
        formatClock(state.overrideUntil, "Override until %H:%M", out, size);
        return;
    }
    if (thermostat.settings.mode == Mode::Auto && state.timeValid) {
        uint32_t next = nextSlotStart(thermostat.schedule, now);
        if (next != 0) {
            formatClock(next, "Next slot at %H:%M", out, size);
        }
    }
}

static void printTempX10(int16_t tempX10) { display.print(tempX10 / 10.0f, 1); }

static void printRight(const char* text, int16_t y) {
    display.setCursor(SCREEN_WIDTH - strlen(text) * CHAR_WIDTH, y);
    display.print(text);
}

/** Up to two size-1 lines, breaking at a space. */
static void printWrapped(const char* text, int16_t y) {
    size_t length = strlen(text);
    size_t breakAt = length;

    if (length > LINE_CHARS) {
        breakAt = LINE_CHARS;
        while (breakAt > 0 && text[breakAt] != ' ') {
            breakAt--;
        }
        if (breakAt == 0) {
            breakAt = LINE_CHARS;
        }
    }

    display.setCursor(0, y);
    display.write(reinterpret_cast<const uint8_t*>(text), breakAt);

    const char* rest = text + breakAt;
    while (*rest == ' ') {
        rest++;
    }
    display.setCursor(0, y + 8);
    display.print(rest);
}

static void drawTime(bool timeValid, const LocalTime& now) {
    char text[6] = "--:--";
    if (timeValid) {
        snprintf(text, sizeof(text), "%02u:%02u", now.minute / 60,
                 now.minute % 60);
    }

    display.setTextSize(1);
    display.setCursor(0, 0);
    display.print(text);
}

static void drawTarget(int16_t targetX10) {
    display.setTextSize(3);
    display.setCursor(0, 12);
    printTempX10(targetX10);
    display.setTextSize(1);
    display.print("C");
}

static void drawMeasurements(const RuntimeState& state) {
    display.setTextSize(1);
    display.setCursor(0, BOTTOM_LINE_Y);
    display.print("Now ");

    if (!state.sensorOk) {
        display.print("--C  --%");
        return;
    }

    printTempX10(state.currentTempX10);
    display.print("C  ");
    display.print(state.humidity);
    display.print("%");
}

static void drawMainScreen(const Thermostat& thermostat, const LocalTime& now,
                           NetworkState network) {
    const Settings& settings = thermostat.settings;
    const RuntimeState& state = thermostat.state;
    drawTime(state.timeValid, now);
    printRight(modeLabel(settings.mode), 0);
    drawTarget(state.effectiveTargetX10);

    if (state.relayOn) {
        display.drawBitmap(SCREEN_WIDTH - HEAT_ICON_SIZE, 16, HEAT_ICON,
                           HEAT_ICON_SIZE, HEAT_ICON_SIZE, SSD1306_WHITE);
    }

    drawMeasurements(state);

    const char* error = errorText(computeErrors(thermostat), network);
    if (error != nullptr) {
        printWrapped(error, ERROR_TEXT_Y);
        return;
    }

    char status[LINE_CHARS + 1];
    formatStatus(thermostat, now, status, sizeof(status));
    display.setCursor(0, ERROR_TEXT_Y);
    display.print(status);
}

static void drawMenuRow(Mode mode, bool selected, bool active) {
    int16_t y = MENU_FIRST_ROW_Y + static_cast<int>(mode) * MENU_ROW_PITCH;
    uint16_t textColor = selected ? SSD1306_BLACK : SSD1306_WHITE;

    if (selected) {
        display.fillRect(0, y, SCREEN_WIDTH, MENU_ROW_HEIGHT, SSD1306_WHITE);
    }

    display.setTextColor(textColor);
    display.setCursor(MENU_TEXT_INSET, y + MENU_TEXT_OFFSET_Y);
    display.print(modeLabel(mode));
    if (active) {
        display.setCursor(SCREEN_WIDTH - MENU_TEXT_INSET - CHAR_WIDTH,
                          y + MENU_TEXT_OFFSET_Y);
        display.print("*");
    }
    display.setTextColor(SSD1306_WHITE);
}

static void drawMenuScreen(const Settings& settings) {
    display.setTextSize(1);
    display.setCursor(0, 0);
    display.print("Mode");

    for (uint8_t i = 0; i < MODE_COUNT; i++) {
        Mode mode = static_cast<Mode>(i);
        drawMenuRow(mode, mode == menuMode, mode == settings.mode);
    }
}

static void drawSetupScreen() {
    QRCode qr;
    uint8_t buffer[qrcode_getBufferSize(QR_VERSION)];
    qrcode_initText(&qr, buffer, QR_VERSION, ECC_LOW, setupQrText());

    int16_t left = (SCREEN_WIDTH - SCREEN_HEIGHT) / 2;
    int16_t margin = (SCREEN_HEIGHT - qr.size * QR_SCALE) / 2;
    display.fillRect(left, 0, SCREEN_HEIGHT, SCREEN_HEIGHT, SSD1306_WHITE);

    for (uint8_t y = 0; y < qr.size; y++) {
        for (uint8_t x = 0; x < qr.size; x++) {
            if (qrcode_getModule(&qr, x, y)) {
                display.fillRect(left + margin + x * QR_SCALE,
                                 margin + y * QR_SCALE, QR_SCALE, QR_SCALE,
                                 SSD1306_BLACK);
            }
        }
    }
}

void renderDisplay(const Thermostat& thermostat, const LocalTime& now,
                   NetworkState network) {
    if (!displayReady) {
        return;
    }

    display.clearDisplay();
    if (network == NetworkState::Setup) {
        drawSetupScreen();
    } else if (menuOpen) {
        drawMenuScreen(thermostat.settings);
    } else {
        drawMainScreen(thermostat, now, network);
    }
    display.display();
}
