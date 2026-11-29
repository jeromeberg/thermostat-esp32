// fake api

const MINUTES_PER_DAY = 1440;

const settings = {
  mode: "auto",
  manualTempX10: 190,
  awayTempX10: 160,
  frostTempX10: 70,
  hysteresisX10: 3,
  sensorOffsetX10: 0,
  minTempX10: 50,
  maxTempX10: 280,
  deviceName: "thermostat",
};

const presets = [
  { id: 0, name: "Night", tempX10: 170 },
  { id: 1, name: "Day", tempX10: 190 },
];

const schedule = Array.from({ length: 7 }, () => [
  { startMin: 7 * 60, presetId: 1 },
  { startMin: 22 * 60, presetId: 0 },
]);

const state = {
  currentTemp: 18.5,
  heating: false,
  override: null,
  configVersion: 0,
};

const mqtt = { host: "", port: 1883, user: "", password: "" };

const startedAt = Date.now();

/** Weekday 0 is Monday, as on the device. */
function localNow() {
  const date = new Date();
  return {
    unix: Math.floor(date.getTime() / 1000),
    weekday: (date.getDay() + 6) % 7,
    minute: date.getHours() * 60 + date.getMinutes(),
    second: date.getSeconds(),
  };
}

/** Local time with offset, as the device sends it: 2026-11-28T14:32:00+01:00 */
function isoLocalTime(date) {
  const pad = (n) => String(Math.abs(n)).padStart(2, "0");
  const offset = -date.getTimezoneOffset();
  const sign = offset >= 0 ? "+" : "-";
  return (
    `${date.getFullYear()}-${pad(date.getMonth() + 1)}-${pad(date.getDate())}` +
    `T${pad(date.getHours())}:${pad(date.getMinutes())}:${pad(date.getSeconds())}` +
    `${sign}${pad(Math.trunc(offset / 60))}:${pad(offset % 60)}`
  );
}

function isScheduleEmpty() {
  return schedule.every((day) => day.length === 0);
}

function findActiveSlot(now) {
  for (let back = 0; back <= 7; back++) {
    const day = schedule[(now.weekday + 7 - back) % 7];
    const candidates = back === 0 ? day.filter((slot) => slot.startMin <= now.minute) : day;
    if (candidates.length > 0) {
      return candidates[candidates.length - 1];
    }
  }
  return null;
}

function nextSlotStart(now) {
  for (let ahead = 0; ahead <= 7; ahead++) {
    const day = schedule[(now.weekday + ahead) % 7];
    const slot = day.find((item) => ahead > 0 || item.startMin > now.minute);
    if (slot) {
      const minutes = ahead * MINUTES_PER_DAY + slot.startMin - now.minute;
      return now.unix - now.second + minutes * 60;
    }
  }
  return 0;
}

function clamp(tempX10) {
  return Math.min(Math.max(tempX10, settings.minTempX10), settings.maxTempX10);
}

function computeTarget(now) {
  switch (settings.mode) {
    case "manual":
      return clamp(settings.manualTempX10);
    case "away":
      return clamp(settings.awayTempX10);
    case "auto":
      if (isScheduleEmpty()) return clamp(settings.frostTempX10);
      if (state.override) return clamp(state.override.tempX10);
      return clamp(presets[findActiveSlot(now).presetId].tempX10);
    default:
      return clamp(settings.frostTempX10);
  }
}

// The fake room warms while heating and cools otherwise, so polling shows changes.
function buildState() {
  const now = localNow();
  if (state.override && now.unix >= state.override.until) {
    state.override = null;
  }
  const target = computeTarget(now);
  state.currentTemp += state.heating ? 0.1 : -0.05;
  const current = Math.round(state.currentTemp * 10) + settings.sensorOffsetX10;
  if (current <= target - settings.hysteresisX10) state.heating = true;
  if (current >= target + settings.hysteresisX10) state.heating = false;

  return {
    mode: settings.mode,
    currentTempX10: current,
    humidity: 45,
    sensorOk: true,
    targetX10: target,
    overrideActive: state.override !== null,
    overrideTempX10: state.override ? state.override.tempX10 : null,
    overrideUntil: state.override ? isoLocalTime(new Date(state.override.until * 1000)) : null,
    heating: state.heating,
    relayOn: state.heating,
    timeValid: true,
    time: isoLocalTime(new Date()),
    errors: settings.mode === "auto" && isScheduleEmpty() ? ["schedule_empty"] : [],
    configVersion: state.configVersion,
  };
}

/** Only the checks the settings form cannot do itself. Returns an error message or null. */
function applySettings(body) {
  const next = { ...settings, ...body };
  if (next.minTempX10 >= next.maxTempX10) return "minTempX10 must be lower than maxTempX10";
  for (const field of ["awayTempX10", "frostTempX10"]) {
    if (next[field] < next.minTempX10 || next[field] > next.maxTempX10) {
      return `${field} must be between min and max`;
    }
  }

  Object.assign(settings, next);
  settings.manualTempX10 = clamp(settings.manualTempX10);
  for (const preset of presets) {
    preset.tempX10 = clamp(preset.tempX10);
  }
  state.configVersion++;
  return null;
}

function onScheduleChanged() {
  if (state.override) {
    state.override = isScheduleEmpty()
      ? null
      : { ...state.override, until: nextSlotStart(localNow()) };
  }
  state.configVersion++;
}

function getSettings() {
  const { mode, manualTempX10, ...rest } = settings;
  return rest;
}

function handleApi(method, url, body) {
  const route = `${method} ${url}`;
  if (route === "GET /api/state") return [200, buildState()];
  if (route === "GET /api/settings") return [200, getSettings()];
  if (route === "GET /api/schedule") return [200, { days: schedule }];
  if (route === "GET /api/presets") return [200, presets];
  if (route === "GET /api/info") {
    return [
      200,
      {
        deviceName: settings.deviceName,
        ip: "127.0.0.1",
        mac: "00:00:00:00:00:00",
        rssi: -50,
        uptimeS: Math.floor((Date.now() - startedAt) / 1000),
      },
    ];
  }
  if (route === "GET /api/mqtt") {
    return [
      200,
      {
        host: mqtt.host,
        port: mqtt.port,
        user: mqtt.user,
        hasPassword: mqtt.password !== "",
        status: mqtt.host ? "connected" : "disabled",
      },
    ];
  }
  if (route === "GET /api/setup/status") return [200, { status: "connected", error: "" }];

  if (body === undefined) return [400, { error: "invalid JSON" }];

  if (route === "POST /api/mode") {
    if (settings.mode !== body.mode) {
      settings.mode = body.mode;
      state.override = null;
    }
    return [200, buildState()];
  }
  if (route === "POST /api/target") {
    const target = clamp(Math.round(body.targetX10 / 5) * 5);
    if (settings.mode === "manual") {
      settings.manualTempX10 = target;
    } else if (settings.mode === "auto" && !isScheduleEmpty()) {
      state.override = { tempX10: target, until: nextSlotStart(localNow()) };
    } else {
      return [409, { error: "target cannot be changed in the current mode" }];
    }
    return [200, buildState()];
  }
  if (route === "PUT /api/settings") {
    const error = applySettings(body);
    return error ? [400, { error }] : [200, getSettings()];
  }
  if (route === "PUT /api/mqtt") {
    if (body.port !== undefined && !(Number.isInteger(body.port) && body.port >= 1 && body.port <= 65535)) {
      return [400, { error: "port must be between 1 and 65535" }];
    }
    Object.assign(mqtt, body);
    return handleApi("GET", "/api/mqtt");
  }
  if (route === "PUT /api/schedule") {
    const days = body.days.map((day) => [...day].sort((a, b) => a.startMin - b.startMin));
    schedule.splice(0, 7, ...days);
    onScheduleChanged();
    return [200, { days: schedule }];
  }
  const presetMatch = url.match(/^\/api\/presets\/(\d)$/);
  if (method === "PUT" && presetMatch) {
    const preset = presets[Number(presetMatch[1])];
    if (!preset) return [404, { error: "unknown preset" }];
    preset.tempX10 = body.tempX10;
    onScheduleChanged();
    return [200, preset];
  }
  if (route === "POST /api/setup/wifi") return [202, { status: "connecting" }];
  return [404, { error: "not found" }];
}

function parseJson(text) {
  try {
    const value = JSON.parse(text);
    return value !== null && typeof value === "object" && !Array.isArray(value) ? value : undefined;
  } catch {
    return undefined;
  }
}

/** Connect-style middleware: answers /api/* and passes everything else on. */
export function mockApi(req, res, next) {
  const url = req.url.split("?")[0];
  if (!url.startsWith("/api/")) {
    next();
    return;
  }

  let text = "";
  req.on("data", (chunk) => (text += chunk));
  req.on("end", () => {
    const [code, data] = handleApi(req.method, url, parseJson(text));
    console.log(`${req.method} ${url} -> ${code}`);
    res.writeHead(code, { "Content-Type": "application/json" });
    res.end(JSON.stringify(data));
  });
}
