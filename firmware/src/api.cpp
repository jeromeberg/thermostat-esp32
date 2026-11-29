#include "api.h"

#include <ArduinoJson.h>
#include <WiFi.h>
#include <limits.h>
#include <stdio.h>
#include <time.h>
#include <uri/UriBraces.h>

#include "mqtt.h"
#include "network.h"
#include "settings.h"

static const char* JSON_TYPE = "application/json";

static WebServer* server = nullptr;
static Thermostat* thermostat = nullptr;

static void sendJson(int code, const JsonDocument& doc) {
    String body;
    serializeJson(doc, body);
    server->send(code, JSON_TYPE, body);
}

static void sendError(int code, const char* message) {
    JsonDocument doc;
    doc["error"] = message;
    sendJson(code, doc);
}

/** Sends the 400 and returns false if the body is not a JSON object. */
static bool parseBody(JsonDocument& doc) {
    if (deserializeJson(doc, server->arg("plain")) || !doc.is<JsonObject>()) {
        sendError(400, "invalid JSON");
        return false;
    }
    return true;
}

/** Local time with offset, e.g. 2026-11-28T14:32:00+01:00 */
static void formatIsoTime(time_t when, char* out, size_t size) {
    struct tm local;
    localtime_r(&when, &local);

    char raw[32];
    strftime(raw, sizeof(raw), "%Y-%m-%dT%H:%M:%S%z", &local);

    size_t length = strlen(raw);
    // strftime gives +0100; ISO 8601 with a colon reads +01:00.
    snprintf(out, size, "%.*s:%s", (int)(length - 2), raw, raw + length - 2);
}

static void addErrors(JsonArray errors, uint8_t flags) {
    if (flags & ERROR_NO_TIME) {
        errors.add("no_time");
    }
    if (flags & ERROR_SCHEDULE_EMPTY) {
        errors.add("schedule_empty");
    }
    if (flags & ERROR_SENSOR) {
        errors.add("sensor");
    }
}

static void addMeasurements(JsonDocument& doc) {
    if (thermostat->state.sensorOk) {
        doc["currentTempX10"] = thermostat->state.currentTempX10;
        doc["humidity"] = thermostat->state.humidity;
    } else {
        doc["currentTempX10"] = nullptr;
        doc["humidity"] = nullptr;
    }
}

static void addTime(JsonDocument& doc) {
    if (!thermostat->state.timeValid) {
        doc["time"] = nullptr;
        return;
    }

    char iso[32];
    formatIsoTime(time(nullptr), iso, sizeof(iso));
    doc["time"] = iso;
}

static void addOverride(JsonDocument& doc) {
    const RuntimeState& state = thermostat->state;
    doc["overrideActive"] = state.overrideActive;
    if (state.overrideActive) {
        char until[32];
        formatIsoTime(state.overrideUntil, until, sizeof(until));
        doc["overrideTempX10"] = state.overrideTempX10;
        doc["overrideUntil"] = until;
    } else {
        doc["overrideTempX10"] = nullptr;
        doc["overrideUntil"] = nullptr;
    }
}

static void buildState(JsonDocument& doc) {
    doc["mode"] = modeName(thermostat->settings.mode);
    addMeasurements(doc);
    doc["sensorOk"] = thermostat->state.sensorOk;
    doc["targetX10"] = thermostat->state.effectiveTargetX10;
    addOverride(doc);
    doc["heating"] = thermostat->state.heating;
    doc["relayOn"] = thermostat->state.relayOn;
    doc["timeValid"] = thermostat->state.timeValid;
    addTime(doc);
    addErrors(doc["errors"].to<JsonArray>(), computeErrors(*thermostat));
    doc["configVersion"] = thermostat->state.configVersion;
}

static void sendState() {
    refreshState(*thermostat, localTimeNow());
    JsonDocument doc;
    buildState(doc);
    sendJson(200, doc);
}

static void handlePostMode() {
    JsonDocument doc;
    if (!parseBody(doc)) {
        return;
    }

    Mode mode;
    if (!parseMode(doc["mode"] | "", mode)) {
        sendError(400, "mode must be off, auto, manual or away");
        return;
    }

    if (setMode(*thermostat, mode)) {
        markSettingsChanged();
    }
    sendState();
}

static bool isIntInRange(JsonVariantConst value, long min, long max) {
    if (!value.is<long>()) {
        return false;
    }
    long number = value.as<long>();
    return number >= min && number <= max;
}

static bool isInt16(JsonVariantConst value) {
    return isIntInRange(value, INT16_MIN, INT16_MAX);
}

static void handlePostTarget() {
    JsonDocument doc;
    if (!parseBody(doc)) {
        return;
    }
    if (!isInt16(doc["targetX10"])) {
        sendError(400, "targetX10 must be an integer");
        return;
    }

    int16_t target = doc["targetX10"].as<int16_t>();
    TargetResult result = setTarget(*thermostat, localTimeNow(), target);
    if (result == TargetResult::Rejected) {
        sendError(409, "target cannot be changed in the current mode");
        return;
    }
    if (result == TargetResult::SettingChanged) {
        markSettingsChanged();
    }
    sendState();
}

static void sendSettings() {
    JsonDocument doc;
    doc["awayTempX10"] = thermostat->settings.awayTempX10;
    doc["frostTempX10"] = thermostat->settings.frostTempX10;
    doc["hysteresisX10"] = thermostat->settings.hysteresisX10;
    doc["sensorOffsetX10"] = thermostat->settings.sensorOffsetX10;
    doc["minTempX10"] = thermostat->settings.minTempX10;
    doc["maxTempX10"] = thermostat->settings.maxTempX10;
    doc["deviceName"] = thermostat->settings.deviceName;
    sendJson(200, doc);
}

/** An absent field is fine. false if present but not an int16. */
static bool readIntField(JsonObjectConst body, const char* key,
                         int16_t& field) {
    JsonVariantConst value = body[key];
    if (value.isNull()) {
        return true;
    }
    if (!isInt16(value)) {
        return false;
    }
    field = value.as<int16_t>();
    return true;
}

/** An absent field is fine. false if present but not a string that fits. */
static bool readNameField(JsonObjectConst body, char* name) {
    JsonVariantConst value = body["deviceName"];
    if (value.isNull()) {
        return true;
    }
    if (!value.is<const char*>() ||
        strlen(value.as<const char*>()) >= DEVICE_NAME_SIZE) {
        return false;
    }
    snprintf(name, DEVICE_NAME_SIZE, "%s", value.as<const char*>());
    return true;
}

/** A message for the first bad field; nullptr if all are valid. */
static const char* applySettingsFields(JsonObjectConst body, Settings& next) {
    if (!readIntField(body, "awayTempX10", next.awayTempX10) ||
        !readIntField(body, "frostTempX10", next.frostTempX10) ||
        !readIntField(body, "hysteresisX10", next.hysteresisX10) ||
        !readIntField(body, "sensorOffsetX10", next.sensorOffsetX10) ||
        !readIntField(body, "minTempX10", next.minTempX10) ||
        !readIntField(body, "maxTempX10", next.maxTempX10)) {
        return "temperature fields must be integers";
    }
    if (!readNameField(body, next.deviceName)) {
        return "deviceName must be a string of at most 31 characters";
    }
    return nullptr;
}

static void commitSettings(const Settings& next) {
    bool nameChanged =
        strcmp(next.deviceName, thermostat->settings.deviceName) != 0;
    thermostat->settings = next;
    markSettingsChanged();
    // Presets are not on the settings form: keep them inside the new bounds.
    if (clampPresets(thermostat->schedule, next)) {
        markScheduleChanged();
    }
    thermostat->state.configVersion++;

    if (nameChanged) {
        setNetworkHostname(thermostat->settings.deviceName);
    }
}

/** Partial object: only the fields sent change. */
static void handlePutSettings() {
    JsonDocument doc;
    if (!parseBody(doc)) {
        return;
    }

    Settings next = thermostat->settings;
    const char* error = applySettingsFields(doc.as<JsonObjectConst>(), next);
    if (error != nullptr) {
        sendError(400, error);
        return;
    }

    // Manual temp is not on the settings form: keep it inside the new bounds.
    if (next.minTempX10 < next.maxTempX10) {
        next.manualTempX10 = clampTarget(next.manualTempX10, next);
    }
    error = settingsError(next);
    if (error != nullptr) {
        sendError(400, error);
        return;
    }

    commitSettings(next);
    sendSettings();
}

static void addDay(JsonArray day, const Schedule& schedule, uint8_t index) {
    for (uint8_t i = 0; i < schedule.slotCount[index]; i++) {
        JsonObject slot = day.add<JsonObject>();
        slot["startMin"] = schedule.slots[index][i].startMin;
        slot["presetId"] = schedule.slots[index][i].presetId;
    }
}

static void sendSchedule() {
    JsonDocument doc;
    JsonArray days = doc["days"].to<JsonArray>();
    for (uint8_t day = 0; day < DAYS_PER_WEEK; day++) {
        addDay(days.add<JsonArray>(), thermostat->schedule, day);
    }
    sendJson(200, doc);
}

static const char* parseSlot(JsonVariantConst value, Slot& slot) {
    if (!isIntInRange(value["startMin"], 0, MINUTES_PER_DAY - 1)) {
        return "startMin must be between 0 and 1439";
    }
    if (!isIntInRange(value["presetId"], 0, UINT8_MAX)) {
        return "presetId must be an integer";
    }
    slot.startMin = value["startMin"].as<uint16_t>();
    slot.presetId = value["presetId"].as<uint8_t>();
    return nullptr;
}

static const char* parseDay(JsonVariantConst value, Schedule& schedule,
                            uint8_t day) {
    if (!value.is<JsonArrayConst>()) {
        return "days must be an array of 7 arrays";
    }
    JsonArrayConst slots = value.as<JsonArrayConst>();
    if (slots.size() > MAX_SLOTS_PER_DAY) {
        return "at most 6 slots per day";
    }

    uint8_t count = 0;
    for (JsonVariantConst slot : slots) {
        const char* error = parseSlot(slot, schedule.slots[day][count]);
        if (error != nullptr) {
            return error;
        }
        count++;
    }
    schedule.slotCount[day] = count;
    return nullptr;
}

/** Sorts each day before validating. nullptr if valid. */
static const char* parseSchedule(JsonVariantConst body, Schedule& schedule) {
    JsonVariantConst days = body["days"];
    if (!days.is<JsonArrayConst>() || days.size() != DAYS_PER_WEEK) {
        return "days must be an array of 7 arrays";
    }

    for (uint8_t day = 0; day < DAYS_PER_WEEK; day++) {
        const char* error = parseDay(days[day], schedule, day);
        if (error != nullptr) {
            return error;
        }
    }
    sortSchedule(schedule);
    return scheduleError(schedule);
}

static void commitScheduleChange() {
    onScheduleChanged(*thermostat, localTimeNow());
    markScheduleChanged();
    thermostat->state.configVersion++;
}

static void handlePutSchedule() {
    JsonDocument doc;
    if (!parseBody(doc)) {
        return;
    }

    Schedule next = thermostat->schedule;
    const char* error = parseSchedule(doc.as<JsonVariantConst>(), next);
    if (error != nullptr) {
        sendError(400, error);
        return;
    }

    thermostat->schedule = next;
    commitScheduleChange();
    sendSchedule();
}

static void fillPreset(JsonObject out, uint8_t id) {
    const Preset& preset = thermostat->schedule.presets[id];
    out["id"] = id;
    out["name"] = preset.name;
    out["tempX10"] = preset.tempX10;
}

static void handleGetPresets() {
    JsonDocument doc;
    JsonArray presets = doc.to<JsonArray>();
    for (uint8_t id = 0; id < PRESET_COUNT; id++) {
        fillPreset(presets.add<JsonObject>(), id);
    }
    sendJson(200, doc);
}

static_assert(PRESET_COUNT <= 10,
              "preset ids in the path are parsed as one digit");

/** -1 if the path does not name a preset. */
static int presetIdFromPath() {
    String id = server->pathArg(0);
    if (id.length() != 1 || id[0] < '0' || id[0] >= '0' + PRESET_COUNT) {
        return -1;
    }
    return id[0] - '0';
}

static void handlePutPreset() {
    int id = presetIdFromPath();
    if (id < 0) {
        sendError(404, "unknown preset");
        return;
    }

    JsonDocument doc;
    if (!parseBody(doc)) {
        return;
    }
    const Settings& settings = thermostat->settings;
    if (!isIntInRange(doc["tempX10"], settings.minTempX10,
                      settings.maxTempX10)) {
        sendError(400, "tempX10 must be an integer between min and max");
        return;
    }

    thermostat->schedule.presets[id].tempX10 = doc["tempX10"].as<int16_t>();
    commitScheduleChange();

    JsonDocument out;
    fillPreset(out.to<JsonObject>(), id);
    sendJson(200, out);
}

static void sendMqtt() {
    const MqttConfig& config = mqttConfig();
    JsonDocument doc;
    doc["host"] = config.host;
    doc["port"] = config.port;
    doc["user"] = config.user;
    doc["hasPassword"] = config.pass[0] != '\0';
    doc["status"] = mqttStatusName(mqttStatus());
    sendJson(200, doc);
}

/** An absent field is fine. false if present but not a string that fits. */
static bool readStringField(JsonObjectConst body, const char* key, char* out,
                            size_t size) {
    JsonVariantConst value = body[key];
    if (value.isNull()) {
        return true;
    }
    if (!value.is<const char*>() || strlen(value.as<const char*>()) >= size) {
        return false;
    }
    snprintf(out, size, "%s", value.as<const char*>());
    return true;
}

/** Partial object: only the fields sent change. An empty host disables MQTT. */
static void handlePutMqtt() {
    JsonDocument doc;
    if (!parseBody(doc)) {
        return;
    }

    JsonObjectConst body = doc.as<JsonObjectConst>();
    MqttConfig next = mqttConfig();
    if (!readStringField(body, "host", next.host, sizeof(next.host))) {
        sendError(400, "host must be a string of at most 63 characters");
        return;
    }
    if (!readStringField(body, "user", next.user, sizeof(next.user))) {
        sendError(400, "user must be a string of at most 32 characters");
        return;
    }
    if (!readStringField(body, "password", next.pass, sizeof(next.pass))) {
        sendError(400, "password must be a string of at most 64 characters");
        return;
    }
    if (!body["port"].isNull()) {
        if (!isIntInRange(body["port"], 1, UINT16_MAX)) {
            sendError(400, "port must be between 1 and 65535");
            return;
        }
        next.port = body["port"].as<uint16_t>();
    }

    setMqttConfig(next);
    sendMqtt();
}

static void handleGetInfo() {
    JsonDocument doc;
    doc["deviceName"] = thermostat->settings.deviceName;
    doc["ip"] = WiFi.localIP().toString();
    doc["mac"] = WiFi.macAddress();
    doc["rssi"] = WiFi.RSSI();
    doc["uptimeS"] = millis() / 1000;
    sendJson(200, doc);
}

static void handleSetupWifi() {
    if (!inSetupMode()) {
        sendError(404, "not in setup mode");
        return;
    }

    JsonDocument doc;
    if (!parseBody(doc)) {
        return;
    }

    const char* ssid = doc["ssid"] | "";
    const char* password = doc["password"] | "";
    if (!startSetupConnection(ssid, password)) {
        sendError(400, "invalid ssid or password");
        return;
    }

    JsonDocument out;
    out["status"] = "connecting";
    sendJson(202, out);
}

static const char* setupStatusName(SetupStatus status) {
    switch (status) {
        case SetupStatus::Connecting:
            return "connecting";
        case SetupStatus::Failed:
            return "failed";
        case SetupStatus::Connected:
            return "connected";
        case SetupStatus::Idle:
            return "idle";
    }
    return "idle";
}

static void handleSetupStatus() {
    if (!inSetupMode()) {
        sendError(404, "not in setup mode");
        return;
    }

    JsonDocument doc;
    doc["status"] = setupStatusName(setupStatus());
    doc["error"] = setupError();
    sendJson(200, doc);
}

void registerApiRoutes(WebServer& webServer, Thermostat& current) {
    server = &webServer;
    thermostat = &current;

    server->on("/api/state", HTTP_GET, sendState);
    server->on("/api/mode", HTTP_POST, handlePostMode);
    server->on("/api/target", HTTP_POST, handlePostTarget);
    server->on("/api/settings", HTTP_GET, sendSettings);
    server->on("/api/settings", HTTP_PUT, handlePutSettings);
    server->on("/api/info", HTTP_GET, handleGetInfo);
    server->on("/api/mqtt", HTTP_GET, sendMqtt);
    server->on("/api/mqtt", HTTP_PUT, handlePutMqtt);
    server->on("/api/schedule", HTTP_GET, sendSchedule);
    server->on("/api/schedule", HTTP_PUT, handlePutSchedule);
    server->on("/api/presets", HTTP_GET, handleGetPresets);
    server->on(UriBraces("/api/presets/{}"), HTTP_PUT, handlePutPreset);
    server->on("/api/setup/wifi", HTTP_POST, handleSetupWifi);
    server->on("/api/setup/status", HTTP_GET, handleSetupStatus);
}
