import html from "./dashboard.html?raw";
import { $, api, clockFromIso, formatTemp, showMessage, STEP_X10 } from "./utils.js";

const ERROR_TEXT = {
  no_time: "No time: schedule unavailable",
  schedule_empty: "Schedule empty",
  sensor: "Sensor error",
};

let context = null;
let currentState = null;

function canAdjustTarget(state) {
  if (state.mode === "manual") {
    return true;
  }
  if (state.mode === "auto") {
    return !state.errors.includes("no_time") && !state.errors.includes("schedule_empty");
  }
  return false;
}

function renderErrors(errors) {
  const list = $("errors");
  list.replaceChildren(
    ...errors.map((code) => {
      const item = document.createElement("li");
      item.textContent = ERROR_TEXT[code] || code;
      return item;
    }),
  );
}

function renderOverride(state) {
  if (!state.overrideActive) {
    $("override").textContent = "None";
    return;
  }
  $("override").textContent =
    `${formatTemp(state.overrideTempX10)} until ${clockFromIso(state.overrideUntil)}`;
}

function renderState(state) {
  currentState = state;
  renderErrors(state.errors);

  $("target").textContent = formatTemp(state.targetX10);
  $("current").textContent = formatTemp(state.currentTempX10);
  $("humidity").textContent = state.humidity === null ? "--" : `${state.humidity} %`;
  $("heating").textContent = state.heating ? "On" : "Off";
  renderOverride(state);

  const adjustable = canAdjustTarget(state);
  $("target-down").disabled = !adjustable;
  $("target-up").disabled = !adjustable;

  if (document.activeElement !== $("mode")) {
    $("mode").value = state.mode;
  }
}

async function stepTarget(direction) {
  if (!currentState) {
    return;
  }

  const message = $("target-message");
  try {
    const state = await api("POST", "/api/target", {
      targetX10: currentState.targetX10 + direction * STEP_X10,
    });
    showMessage(message, "");
    context.applyState(state);
  } catch (error) {
    showMessage(message, error.message, "error");
  }
}

async function changeMode() {
  const message = $("target-message");
  try {
    const state = await api("POST", "/api/mode", { mode: $("mode").value });
    showMessage(message, "");
    context.applyState(state);
  } catch (error) {
    showMessage(message, error.message, "error");
    await context.refreshState();
  }
}

export const dashboardView = {
  html,

  init(appContext) {
    context = appContext;
    $("target-down").addEventListener("click", () => stepTarget(-1));
    $("target-up").addEventListener("click", () => stepTarget(1));
    $("mode").addEventListener("change", changeMode);
  },

  onState: renderState,
};
