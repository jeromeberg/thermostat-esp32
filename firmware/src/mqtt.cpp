#include "mqtt.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <esp_mac.h>
#include <math.h>
#include <mqtt_client.h>
#include <stdlib.h>
#include <string.h>

#include <atomic>

#include "network.h"

static constexpr size_t TOPIC_SIZE = 64;
static constexpr size_t PAYLOAD_SIZE = 16;
static constexpr uint8_t COMMAND_QUEUE_LENGTH = 8;
static constexpr int QOS = 1;
static constexpr int KEEPALIVE_S = 30;
// The discovery message is about 2 KB and must fit in one buffer.
static constexpr int OUT_BUFFER_SIZE = 3072;

enum class CommandKind : uint8_t { Mode, Target, Preset };

struct Command {
    CommandKind kind;
    char payload[PAYLOAD_SIZE];
};

/** Measurements are zeroed when the sensor fails, so states compare by field. */
struct PublishedState {
    Mode mode;
    int16_t targetX10;
    bool sensorOk;
    int16_t currentX10;
    uint8_t humidity;
    bool heating;
};

static Thermostat* thermostat = nullptr;
static MqttConfig config = {};
static esp_mqtt_client_handle_t client = nullptr;
static QueueHandle_t commands = nullptr;
static bool restartPending = false;

// Written by the esp-mqtt task, read by the loop task.
static std::atomic<bool> connected{false};
static std::atomic<bool> justConnected{false};

static char deviceId[24];
static char availabilityTopic[TOPIC_SIZE];
static char stateTopic[TOPIC_SIZE];
static char commandPrefix[TOPIC_SIZE];
static char commandFilter[TOPIC_SIZE];
static char discoveryTopic[TOPIC_SIZE];

static bool discoveryDue = false;
static bool statePublished = false;
static PublishedState lastState = {};
static uint32_t lastConfigVersion = 0;

static String topic(const char* suffix) {
    return String(deviceId) + "/" + suffix;
}

static String uniqueId(const char* entity) {
    return String(deviceId) + "_" + entity;
}

/** Stable across renames: the last three bytes of the station MAC. */
static void buildTopics() {
    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    snprintf(deviceId, sizeof(deviceId), "thermostat-%02x%02x%02x", mac[3],
             mac[4], mac[5]);
    snprintf(availabilityTopic, TOPIC_SIZE, "%s/availability", deviceId);
    snprintf(stateTopic, TOPIC_SIZE, "%s/state", deviceId);
    snprintf(commandPrefix, TOPIC_SIZE, "%s/set/", deviceId);
    snprintf(commandFilter, TOPIC_SIZE, "%s/set/+", deviceId);
    snprintf(discoveryTopic, TOPIC_SIZE, "homeassistant/device/%s/config",
             deviceId);
}

/* EVENTS (esp-mqtt task) */

static bool equalsName(const char* text, size_t length, const char* name) {
    return strlen(name) == length && strncmp(text, name, length) == 0;
}

static bool parseCommandKind(const char* name, size_t length,
                             CommandKind& kind) {
    if (equalsName(name, length, "mode")) {
        kind = CommandKind::Mode;
    } else if (equalsName(name, length, "target")) {
        kind = CommandKind::Target;
    } else if (equalsName(name, length, "preset")) {
        kind = CommandKind::Preset;
    } else {
        return false;
    }
    return true;
}

static void queueCommand(const esp_mqtt_event_t& event) {
    // Commands are a few bytes: a fragmented or long message is not one.
    if (event.current_data_offset != 0 ||
        event.data_len != event.total_data_len ||
        event.data_len >= (int)PAYLOAD_SIZE) {
        return;
    }
    size_t prefixLength = strlen(commandPrefix);
    if (event.topic_len <= (int)prefixLength ||
        strncmp(event.topic, commandPrefix, prefixLength) != 0) {
        return;
    }

    Command command;
    if (!parseCommandKind(event.topic + prefixLength,
                          event.topic_len - prefixLength, command.kind)) {
        return;
    }
    memcpy(command.payload, event.data, event.data_len);
    command.payload[event.data_len] = '\0';
    xQueueSend(commands, &command, 0);
}

static void onMqttEvent(void*, esp_event_base_t, int32_t id, void* data) {
    esp_mqtt_event_handle_t event = static_cast<esp_mqtt_event_handle_t>(data);
    switch (static_cast<esp_mqtt_event_id_t>(id)) {
        case MQTT_EVENT_CONNECTED:
            esp_mqtt_client_subscribe(event->client, commandFilter, QOS);
            esp_mqtt_client_publish(event->client, availabilityTopic, "online",
                                    0, QOS, 1);
            connected = true;
            justConnected = true;
            break;
        case MQTT_EVENT_DISCONNECTED:
            connected = false;
            break;
        case MQTT_EVENT_DATA:
            queueCommand(*event);
            break;
        default:
            break;
    }
}

/* CLIENT */

static void startClient() {
    esp_mqtt_client_config_t settings = {};
    settings.host = config.host;
    settings.port = config.port;
    settings.transport = MQTT_TRANSPORT_OVER_TCP;
    settings.client_id = deviceId;
    if (config.user[0] != '\0') {
        settings.username = config.user;
        settings.password = config.pass;
    }
    settings.keepalive = KEEPALIVE_S;
    settings.lwt_topic = availabilityTopic;
    settings.lwt_msg = "offline";
    settings.lwt_qos = QOS;
    settings.lwt_retain = 1;
    settings.out_buffer_size = OUT_BUFFER_SIZE;

    client = esp_mqtt_client_init(&settings);
    if (client == nullptr) {
        return;
    }
    esp_mqtt_client_register_event(client, MQTT_EVENT_ANY, onMqttEvent,
                                   nullptr);
    esp_mqtt_client_start(client);
}

/** Blocks briefly: only on config changes and setup mode. */
static void stopClient() {
    if (connected) {
        // A clean disconnect does not trigger the will.
        esp_mqtt_client_publish(client, availabilityTopic, "offline", 0, QOS,
                                1);
    }
    esp_mqtt_client_destroy(client);
    client = nullptr;
    connected = false;
    justConnected = false;
    statePublished = false;
}

static void updateClient() {
    bool enabled = config.host[0] != '\0' && !inSetupMode();
    if (client != nullptr && (!enabled || restartPending)) {
        stopClient();
    }
    restartPending = false;

    if (client == nullptr && enabled &&
        networkState() == NetworkState::Connected) {
        startClient();
    }
}

/* COMMANDS */

static void applyMode(Mode mode) {
    if (setMode(*thermostat, mode)) {
        markSettingsChanged();
    }
}

static void applyTarget(const char* payload) {
    char* end = nullptr;
    float value = strtof(payload, &end);
    if (end == payload || *end != '\0' || !isfinite(value) ||
        fabsf(value) > 100.0f) {
        return;
    }

    TargetResult result = setTarget(*thermostat, localTimeNow(), toX10(value));
    if (result == TargetResult::SettingChanged) {
        markSettingsChanged();
    }
}

static void applyCommand(const Command& command) {
    Mode mode;
    switch (command.kind) {
        case CommandKind::Mode:
            if (modeFromHaHvac(command.payload, mode)) {
                applyMode(mode);
            }
            break;
        case CommandKind::Preset:
            if (modeFromHaPreset(thermostat->settings.mode, command.payload,
                                 mode)) {
                applyMode(mode);
            }
            break;
        case CommandKind::Target:
            applyTarget(command.payload);
            break;
    }
}

static void applyCommands() {
    Command command;
    bool received = false;
    while (xQueueReceive(commands, &command, 0) == pdTRUE) {
        applyCommand(command);
        received = true;
    }
    if (received) {
        refreshState(*thermostat, localTimeNow());
        // Republish even if nothing changed, so HA drops a rejected value.
        statePublished = false;
    }
}

/* PUBLISHING */

static bool enqueue(const char* topicName, const String& payload) {
    return esp_mqtt_client_enqueue(client, topicName, payload.c_str(),
                                   payload.length(), QOS, 1, true) >= 0;
}

static void addAvailability(JsonObject component) {
    component["availability_topic"] = availabilityTopic;
}

static void addClimate(JsonObject climate) {
    const Settings& settings = thermostat->settings;
    climate["platform"] = "climate";
    climate["unique_id"] = uniqueId("climate");
    climate["name"] = nullptr;
    addAvailability(climate);

    JsonArray modes = climate["modes"].to<JsonArray>();
    modes.add("off");
    modes.add("auto");
    modes.add("heat");
    climate["preset_modes"].to<JsonArray>().add("away");

    climate["mode_command_topic"] = topic("set/mode");
    climate["mode_state_topic"] = stateTopic;
    climate["mode_state_template"] = "{{ value_json.mode }}";
    climate["preset_mode_command_topic"] = topic("set/preset");
    climate["preset_mode_state_topic"] = stateTopic;
    climate["preset_mode_value_template"] = "{{ value_json.preset }}";
    climate["temperature_command_topic"] = topic("set/target");
    climate["temperature_state_topic"] = stateTopic;
    climate["temperature_state_template"] = "{{ value_json.target }}";
    climate["current_temperature_topic"] = stateTopic;
    climate["current_temperature_template"] = "{{ value_json.current }}";
    climate["current_humidity_topic"] = stateTopic;
    climate["current_humidity_template"] = "{{ value_json.humidity }}";
    climate["action_topic"] = stateTopic;
    climate["action_template"] =
        "{{ 'heating' if value_json.heating else 'idle' }}";

    climate["min_temp"] = settings.minTempX10 / 10.0;
    climate["max_temp"] = settings.maxTempX10 / 10.0;
    climate["temp_step"] = TEMP_STEP_X10 / 10.0;
    climate["precision"] = 0.1;
    climate["temperature_unit"] = "C";
}

static void addSensor(JsonObject sensor, const char* key,
                      const char* deviceClass, const char* unit,
                      const char* valueTemplate) {
    sensor["platform"] = "sensor";
    sensor["unique_id"] = uniqueId(key);
    sensor["device_class"] = deviceClass;
    sensor["state_class"] = "measurement";
    sensor["unit_of_measurement"] = unit;
    sensor["state_topic"] = stateTopic;
    sensor["value_template"] = valueTemplate;
    addAvailability(sensor);
}

/** Device-based discovery: one retained message for all entities. */
static String buildDiscovery() {
    JsonDocument doc;
    JsonObject device = doc["device"].to<JsonObject>();
    device["identifiers"].to<JsonArray>().add(deviceId);
    device["name"] = thermostat->settings.deviceName;
    device["model"] = "ESP32 thermostat";
    doc["origin"]["name"] = "thermostat";

    JsonObject components = doc["components"].to<JsonObject>();
    addClimate(components["climate"].to<JsonObject>());
    addSensor(components["temperature"].to<JsonObject>(), "temperature",
              "temperature", "°C", "{{ value_json.current }}");
    addSensor(components["humidity"].to<JsonObject>(), "humidity",
              "humidity", "%", "{{ value_json.humidity }}");

    String payload;
    serializeJson(doc, payload);
    return payload;
}

static PublishedState currentState() {
    const RuntimeState& state = thermostat->state;
    PublishedState out = {};
    out.mode = thermostat->settings.mode;
    out.targetX10 = state.effectiveTargetX10;
    out.sensorOk = state.sensorOk;
    if (state.sensorOk) {
        out.currentX10 = state.currentTempX10;
        out.humidity = state.humidity;
    }
    out.heating = state.heating;
    return out;
}

static bool sameState(const PublishedState& a, const PublishedState& b) {
    return a.mode == b.mode && a.targetX10 == b.targetX10 &&
           a.sensorOk == b.sensorOk && a.currentX10 == b.currentX10 &&
           a.humidity == b.humidity && a.heating == b.heating;
}

/** null measurements render as "None", which HA reads as unknown. */
static String buildState(const PublishedState& state) {
    JsonDocument doc;
    doc["mode"] = haHvacMode(state.mode);
    doc["preset"] = haPreset(state.mode);
    doc["target"] = state.targetX10 / 10.0;
    if (state.sensorOk) {
        doc["current"] = state.currentX10 / 10.0;
        doc["humidity"] = state.humidity;
    } else {
        doc["current"] = nullptr;
        doc["humidity"] = nullptr;
    }
    doc["heating"] = state.heating;

    String payload;
    serializeJson(doc, payload);
    return payload;
}

static void publishDiscoveryIfDue() {
    uint32_t version = thermostat->state.configVersion;
    if (version != lastConfigVersion) {
        lastConfigVersion = version;
        discoveryDue = true;
    }
    if (discoveryDue && enqueue(discoveryTopic, buildDiscovery())) {
        discoveryDue = false;
    }
}

static void publishStateIfChanged() {
    PublishedState state = currentState();
    if (statePublished && sameState(state, lastState)) {
        return;
    }
    if (enqueue(stateTopic, buildState(state))) {
        lastState = state;
        statePublished = true;
    }
}

/* PUBLIC */

void setupMqtt(Thermostat& current) {
    thermostat = &current;
    config = loadMqttConfig();
    commands = xQueueCreate(COMMAND_QUEUE_LENGTH, sizeof(Command));
    buildTopics();
}

void updateMqtt() {
    updateClient();
    if (client == nullptr) {
        return;
    }

    applyCommands();
    if (!connected) {
        return;
    }
    if (justConnected.exchange(false)) {
        discoveryDue = true;
        statePublished = false;
    }
    publishDiscoveryIfDue();
    publishStateIfChanged();
}

const MqttConfig& mqttConfig() { return config; }

void setMqttConfig(const MqttConfig& next) {
    config = next;
    saveMqttConfig(config);
    restartPending = true;
}

MqttStatus mqttStatus() {
    if (config.host[0] == '\0') {
        return MqttStatus::Disabled;
    }
    return connected ? MqttStatus::Connected : MqttStatus::Connecting;
}

const char* mqttStatusName(MqttStatus status) {
    switch (status) {
        case MqttStatus::Disabled:
            return "disabled";
        case MqttStatus::Connecting:
            return "connecting";
        case MqttStatus::Connected:
            return "connected";
    }
    return "disabled";
}
