import { dashboardView } from "./dashboard.js";
import { scheduleView } from "./schedule.js";
import { settingsView } from "./settings.js";
import { $, api, clockFromIso } from "./utils.js";

const POLL_INTERVAL_MS = 2000;

/**
 * Each view has `html` and `init(context)`, and optionally `open()` (tab shown),
 * `onState(state)` (every poll) and `onConfigChanged()` (settings or schedule changed elsewhere).
 */
const VIEWS = { dashboard: dashboardView, schedule: scheduleView, settings: settingsView };

// Each path must also be routed to index.html by the firmware (firmware/src/web.cpp).
const ROUTES = {
  "/": "dashboard",
  "/schedule": "schedule",
  "/settings": "settings",
};

let lastConfigVersion = null;
let activeTab = null;

function applyState(state) {
  $("clock").textContent = state.time ? clockFromIso(state.time) : "--:--";
  for (const view of Object.values(VIEWS)) {
    view.onState?.(state);
  }
}

async function loadInfo() {
  const info = await api("GET", "/api/info");
  $("device-name").textContent = info.deviceName;
  document.title = info.deviceName;
}

async function onConfigChanged() {
  await loadInfo();
  await VIEWS[activeTab].onConfigChanged?.();
}

async function refreshState() {
  try {
    const state = await api("GET", "/api/state");
    applyState(state);
    if (lastConfigVersion !== null && state.configVersion !== lastConfigVersion) {
      await onConfigChanged();
    }
    lastConfigVersion = state.configVersion;
  } catch (error) {
    $("clock").textContent = "offline";
  }
}

async function poll() {
  await refreshState();
  setTimeout(poll, POLL_INTERVAL_MS);
}

async function openTab(name) {
  activeTab = name;
  for (const tab of document.querySelectorAll(".tab")) {
    tab.classList.toggle("active", tab.dataset.tab === name);
  }
  for (const panel of document.querySelectorAll(".panel")) {
    panel.hidden = panel.id !== name;
  }
  await VIEWS[name].open?.();
}

/** Unknown paths show the dashboard and are rewritten to "/". */
function openCurrentPath() {
  const path = location.pathname.replace(/(.)\/+$/, "$1");
  if (!(path in ROUTES)) {
    history.replaceState(null, "", "/");
  }
  return openTab(ROUTES[path] || "dashboard");
}

function navigate(event) {
  // Leave modified clicks (new tab, new window) to the browser.
  if (event.button !== 0 || event.metaKey || event.ctrlKey || event.shiftKey || event.altKey) {
    return;
  }
  event.preventDefault();
  const path = event.currentTarget.getAttribute("href");
  if (path !== location.pathname) {
    history.pushState(null, "", path);
  }
  openCurrentPath();
}

function mountViews() {
  const context = { refreshState, applyState };
  for (const [name, view] of Object.entries(VIEWS)) {
    $(name).innerHTML = view.html;
    view.init(context);
  }
}

function bindEvents() {
  for (const tab of document.querySelectorAll(".tab")) {
    tab.addEventListener("click", navigate);
  }
  window.addEventListener("popstate", openCurrentPath);
}

async function start() {
  mountViews();
  bindEvents();
  openCurrentPath();
  loadInfo().catch(() => {});
  await poll();
}

start();
