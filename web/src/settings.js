import html from "./settings.html?raw";
import { $, api, showMessage } from "./utils.js";

const SETTINGS_FIELDS_X10 = [
  "awayTempX10",
  "frostTempX10",
  "minTempX10",
  "maxTempX10",
  "sensorOffsetX10",
  "hysteresisX10",
];

let context = null;

async function loadSettings() {
  const settings = await api("GET", "/api/settings");
  const form = $("settings-form");
  for (const field of SETTINGS_FIELDS_X10) {
    form.elements[field].value = settings[field] / 10;
  }
  form.elements.deviceName.value = settings.deviceName;
}

function readSettingsForm() {
  const form = $("settings-form");
  const body = { deviceName: form.elements.deviceName.value.trim() };
  for (const field of SETTINGS_FIELDS_X10) {
    body[field] = Math.round(parseFloat(form.elements[field].value) * 10);
  }
  return body;
}

async function saveSettings(event) {
  event.preventDefault();
  const message = $("settings-message");
  try {
    await api("PUT", "/api/settings", readSettingsForm());
    showMessage(message, "Saved.", "ok");
    await context.refreshState();
  } catch (error) {
    showMessage(message, error.message, "error");
  }
}

const MQTT_STATUS_TEXT = {
  disabled: "Disabled",
  connecting: "Connecting to the broker...",
  connected: "Connected",
};

async function loadMqtt() {
  const mqtt = await api("GET", "/api/mqtt");
  const form = $("mqtt-form");
  form.elements.host.value = mqtt.host;
  form.elements.port.value = mqtt.port;
  form.elements.user.value = mqtt.user;
  form.elements.password.value = "";
  form.elements.password.placeholder = mqtt.hasPassword ? "Unchanged" : "";
  $("mqtt-status").textContent = `Status: ${MQTT_STATUS_TEXT[mqtt.status] || mqtt.status}`;
}

/** A blank password keeps the saved one. */
function readMqttForm() {
  const form = $("mqtt-form");
  const body = {
    host: form.elements.host.value.trim(),
    port: Number(form.elements.port.value),
    user: form.elements.user.value.trim(),
  };
  if (form.elements.password.value !== "") {
    body.password = form.elements.password.value;
  }
  return body;
}

async function saveMqtt(event) {
  event.preventDefault();
  const message = $("mqtt-message");
  try {
    await api("PUT", "/api/mqtt", readMqttForm());
    showMessage(message, "Saved.", "ok");
    await loadMqtt();
  } catch (error) {
    showMessage(message, error.message, "error");
  }
}

export const settingsView = {
  html,

  init(appContext) {
    context = appContext;
    $("settings-form").addEventListener("submit", saveSettings);
    $("mqtt-form").addEventListener("submit", saveMqtt);
  },

  async open() {
    showMessage($("settings-message"), "");
    showMessage($("mqtt-message"), "");
    await Promise.all([loadSettings(), loadMqtt()]);
  },

  onConfigChanged: loadSettings,
};
