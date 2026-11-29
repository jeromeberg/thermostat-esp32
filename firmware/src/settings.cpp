#include "settings.h"

#include <Arduino.h>
#include <Preferences.h>

static const char* NVS_NAMESPACE = "settings";
static const char* SCHEDULE_NAMESPACE = "schedule";
static constexpr unsigned long SAVE_DELAY_MS = 5000;

struct PendingSave {
    bool pending;
    unsigned long changedAt;
};

static PendingSave settingsSave = {false, 0};
static PendingSave scheduleSave = {false, 0};

static void markPending(PendingSave& save) {
    save.pending = true;
    save.changedAt = millis();
}

static bool isSaveDue(const PendingSave& save) {
    return save.pending && millis() - save.changedAt >= SAVE_DELAY_MS;
}

static Mode readMode(Preferences& prefs, Mode fallback) {
    uint8_t value = prefs.getUChar("mode", static_cast<uint8_t>(fallback));
    return isValidMode(value) ? static_cast<Mode>(value) : fallback;
}

static Settings readSettings(Preferences& prefs) {
    Settings defaults = defaultSettings();
    Settings settings = defaults;

    settings.mode = readMode(prefs, defaults.mode);
    settings.manualTempX10 = prefs.getShort("manual", defaults.manualTempX10);
    settings.awayTempX10 = prefs.getShort("away", defaults.awayTempX10);
    settings.frostTempX10 = prefs.getShort("frost", defaults.frostTempX10);
    settings.hysteresisX10 = prefs.getShort("hyst", defaults.hysteresisX10);
    settings.sensorOffsetX10 =
        prefs.getShort("offset", defaults.sensorOffsetX10);
    settings.minTempX10 = prefs.getShort("min", defaults.minTempX10);
    settings.maxTempX10 = prefs.getShort("max", defaults.maxTempX10);

    if (prefs.isKey("name")) {
        prefs.getString("name", settings.deviceName,
                        sizeof(settings.deviceName));
    }
    return settings;
}

static void writeSettings(Preferences& prefs, const Settings& settings) {
    prefs.putUChar("mode", static_cast<uint8_t>(settings.mode));
    prefs.putShort("manual", settings.manualTempX10);
    prefs.putShort("away", settings.awayTempX10);
    prefs.putShort("frost", settings.frostTempX10);
    prefs.putShort("hyst", settings.hysteresisX10);
    prefs.putShort("offset", settings.sensorOffsetX10);
    prefs.putShort("min", settings.minTempX10);
    prefs.putShort("max", settings.maxTempX10);
    prefs.putString("name", settings.deviceName);
}

Settings loadSettings() {
    Preferences prefs;
    if (!prefs.begin(NVS_NAMESPACE, true)) {
        return defaultSettings();
    }

    Settings settings = readSettings(prefs);
    prefs.end();
    return isValidSettings(settings) ? settings : defaultSettings();
}

void markSettingsChanged() { markPending(settingsSave); }

void saveSettingsIfDue(const Settings& settings) {
    if (!isSaveDue(settingsSave)) {
        return;
    }

    Preferences prefs;
    if (!prefs.begin(NVS_NAMESPACE, false)) {
        return;
    }
    writeSettings(prefs, settings);
    prefs.end();
    settingsSave.pending = false;
}

static String presetKey(uint8_t id) { return String("p") + id; }

static void readPresets(Preferences& prefs, Schedule& schedule) {
    for (uint8_t id = 0; id < PRESET_COUNT; id++) {
        Preset& preset = schedule.presets[id];
        preset.tempX10 = prefs.getShort(presetKey(id).c_str(), preset.tempX10);
    }
}

/** A size mismatch means an older layout: ignore it rather than misread. */
static bool readExactBlob(Preferences& prefs, const char* key, void* out,
                          size_t size) {
    if (!prefs.isKey(key) || prefs.getBytesLength(key) != size) {
        return false;
    }
    return prefs.getBytes(key, out, size) == size;
}

/** Leaves the schedule untouched unless both blobs read. */
static void readSlots(Preferences& prefs, Schedule& schedule) {
    uint8_t counts[DAYS_PER_WEEK];
    Slot slots[DAYS_PER_WEEK][MAX_SLOTS_PER_DAY];
    if (!readExactBlob(prefs, "counts", counts, sizeof(counts)) ||
        !readExactBlob(prefs, "slots", slots, sizeof(slots))) {
        return;
    }
    memcpy(schedule.slotCount, counts, sizeof(counts));
    memcpy(schedule.slots, slots, sizeof(slots));
}

Schedule loadSchedule() {
    Schedule schedule = defaultSchedule();
    Preferences prefs;
    if (!prefs.begin(SCHEDULE_NAMESPACE, true)) {
        return schedule;
    }

    readPresets(prefs, schedule);
    readSlots(prefs, schedule);
    prefs.end();

    sortSchedule(schedule);
    return scheduleError(schedule) == nullptr ? schedule : defaultSchedule();
}

void markScheduleChanged() { markPending(scheduleSave); }

static void writeSchedule(Preferences& prefs, const Schedule& schedule) {
    for (uint8_t id = 0; id < PRESET_COUNT; id++) {
        prefs.putShort(presetKey(id).c_str(), schedule.presets[id].tempX10);
    }
    prefs.putBytes("counts", schedule.slotCount, sizeof(schedule.slotCount));
    prefs.putBytes("slots", schedule.slots, sizeof(schedule.slots));
}

void saveScheduleIfDue(const Schedule& schedule) {
    if (!isSaveDue(scheduleSave)) {
        return;
    }

    Preferences prefs;
    if (!prefs.begin(SCHEDULE_NAMESPACE, false)) {
        return;
    }
    writeSchedule(prefs, schedule);
    prefs.end();
    scheduleSave.pending = false;
}

static const char* WIFI_NAMESPACE = "wifi";

bool loadWifiCredentials(WifiCredentials& credentials) {
    credentials = {};
    Preferences prefs;
    if (!prefs.begin(WIFI_NAMESPACE, true)) {
        return false;
    }

    if (prefs.isKey("ssid")) {
        prefs.getString("ssid", credentials.ssid, sizeof(credentials.ssid));
    }
    if (prefs.isKey("pass")) {
        prefs.getString("pass", credentials.pass, sizeof(credentials.pass));
    }
    prefs.end();
    return credentials.ssid[0] != '\0';
}

void saveWifiCredentials(const WifiCredentials& credentials) {
    Preferences prefs;
    if (!prefs.begin(WIFI_NAMESPACE, false)) {
        return;
    }

    prefs.putString("ssid", credentials.ssid);
    prefs.putString("pass", credentials.pass);
    prefs.end();
}

static const char* MQTT_NAMESPACE = "mqtt";

static void readString(Preferences& prefs, const char* key, char* out,
                       size_t size) {
    if (prefs.isKey(key)) {
        prefs.getString(key, out, size);
    }
}

MqttConfig loadMqttConfig() {
    MqttConfig config = {};
    config.port = MQTT_DEFAULT_PORT;
    Preferences prefs;
    if (!prefs.begin(MQTT_NAMESPACE, true)) {
        return config;
    }

    readString(prefs, "host", config.host, sizeof(config.host));
    config.port = prefs.getUShort("port", MQTT_DEFAULT_PORT);
    readString(prefs, "user", config.user, sizeof(config.user));
    readString(prefs, "pass", config.pass, sizeof(config.pass));
    prefs.end();
    return config;
}

void saveMqttConfig(const MqttConfig& config) {
    Preferences prefs;
    if (!prefs.begin(MQTT_NAMESPACE, false)) {
        return;
    }

    prefs.putString("host", config.host);
    prefs.putUShort("port", config.port);
    prefs.putString("user", config.user);
    prefs.putString("pass", config.pass);
    prefs.end();
}
