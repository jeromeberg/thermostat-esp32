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

export const settingsView = {
  html,

  init(appContext) {
    context = appContext;
    $("settings-form").addEventListener("submit", saveSettings);
  },

  async open() {
    showMessage($("settings-message"), "");
    await loadSettings();
  },

  onConfigChanged: loadSettings,
};
