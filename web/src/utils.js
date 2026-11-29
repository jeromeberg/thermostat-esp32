export const STEP_X10 = 5;
export const MINUTES_PER_DAY = 1440;

export function $(id) {
  return document.getElementById(id);
}

export function formatTemp(x10) {
  return x10 === null || x10 === undefined ? "--" : `${(x10 / 10).toFixed(1)} °C`;
}

/** HH:MM of an ISO local time such as 2026-11-28T14:32:00+01:00, as the device sends it. */
export function clockFromIso(iso) {
  return iso.substring(11, 16);
}

export function minutesToTime(minutes) {
  const hours = String(Math.floor(minutes / 60)).padStart(2, "0");
  return `${hours}:${String(minutes % 60).padStart(2, "0")}`;
}

export function timeToMinutes(text) {
  const [hours, minutes] = text.split(":").map(Number);
  return hours * 60 + minutes;
}

export function showMessage(element, text, kind) {
  element.textContent = text;
  element.className = `message ${kind || ""}`;
}

export function element(tag, className, text) {
  const node = document.createElement(tag);
  if (className) {
    node.className = className;
  }
  if (text !== undefined) {
    node.textContent = text;
  }
  return node;
}

export function button(className, text, label, onClick) {
  const node = element("button", className, text);
  node.type = "button";
  if (label) {
    node.setAttribute("aria-label", label);
  }
  node.addEventListener("click", onClick);
  return node;
}

/** Throws an Error carrying the API error message on a non-2xx status. */
export async function api(method, path, body) {
  const options = { method, headers: {} };
  if (body !== undefined) {
    options.headers["Content-Type"] = "application/json";
    options.body = JSON.stringify(body);
  }

  const response = await fetch(path, options);
  const data = await response.json().catch(() => ({}));
  if (!response.ok) {
    throw new Error(data.error || `HTTP ${response.status}`);
  }
  return data;
}
