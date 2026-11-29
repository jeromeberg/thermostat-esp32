import html from "./schedule.html?raw";
import {
  $,
  api,
  button,
  element,
  formatTemp,
  minutesToTime,
  MINUTES_PER_DAY,
  showMessage,
  STEP_X10,
  timeToMinutes,
} from "./utils.js";

const MAX_SLOTS_PER_DAY = 6;
const DAY_NAMES = ["Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"];
const SNAP_MIN = 15;
const PRESET_COLORS = { 0: "#3f51b5", 1: "#f9a825" };
const FALLBACK_COLOR = "#78909c";
const SHORT_DAY_NAMES = DAY_NAMES.map((name) => name.slice(0, 3));

let context = null;
let lastState = null;
let presets = [];
let scheduleDraft = null;
let scheduleDirty = false;
let tempBounds = { min: 50, max: 280 };
let dayRows = [];
/** The slot open in the editor: { day, slot }, or null. */
let selected = null;
let drag = null;

function presetColor(id) {
  return PRESET_COLORS[id] || FALLBACK_COLOR;
}

function presetName(id) {
  const preset = presets.find((item) => item.id === id);
  return preset ? preset.name : `Preset ${id}`;
}

function percent(minutes) {
  return `${(minutes / MINUTES_PER_DAY) * 100}%`;
}

function snap(minutes) {
  return Math.round(minutes / SNAP_MIN) * SNAP_MIN;
}

function minuteAt(bar, clientX) {
  const rect = bar.getBoundingClientRect();
  const ratio = Math.min(Math.max((clientX - rect.left) / rect.width, 0), 1);
  return ratio * MINUTES_PER_DAY;
}

function presetCard(preset) {
  const card = element("div", "card target preset");
  card.style.setProperty("--preset-color", presetColor(preset.id));

  const down = button("step", "−", `Lower ${preset.name}`, () => stepPreset(preset, -1));
  const up = button("step", "+", `Raise ${preset.name}`, () => stepPreset(preset, 1));
  down.disabled = preset.tempX10 - STEP_X10 < tempBounds.min;
  up.disabled = preset.tempX10 + STEP_X10 > tempBounds.max;

  const body = element("div");
  body.append(
    element("div", "label", preset.name),
    element("div", "big", formatTemp(preset.tempX10)),
  );
  card.append(down, body, up);
  return card;
}

function renderPresets() {
  $("presets").replaceChildren(...presets.map(presetCard));
}

async function stepPreset(preset, direction) {
  const message = $("presets-message");
  try {
    const tempX10 = preset.tempX10 + direction * STEP_X10;
    Object.assign(preset, await api("PUT", `/api/presets/${preset.id}`, { tempX10 }));
    showMessage(message, "");
    renderPresets();
    await context.refreshState();
  } catch (error) {
    showMessage(message, error.message, "error");
  }
}

function sortDay(day) {
  return scheduleDraft[day].sort((a, b) => a.startMin - b.startMin);
}

/** The preset in force at midnight: the last slot of the closest earlier day, wrapping round the week. */
function carriedPresetId(day) {
  for (let back = 1; back <= DAY_NAMES.length; back++) {
    const slots = scheduleDraft[(day + DAY_NAMES.length - back) % DAY_NAMES.length];
    if (slots.length > 0) {
      return slots[slots.length - 1].presetId;
    }
  }
  return null;
}

function presetIdAt(day, minute) {
  const before = scheduleDraft[day].filter((slot) => slot.startMin <= minute);
  return before.length > 0 ? before[before.length - 1].presetId : carriedPresetId(day);
}

/** With two presets, the other one. */
function nextPresetId(id) {
  const index = presets.findIndex((preset) => preset.id === id);
  return presets[(index + 1) % presets.length].id;
}

function segment(startMin, endMin, presetId) {
  const node = element("div", presetId === null ? "segment empty" : "segment");
  node.style.left = percent(startMin);
  node.style.width = percent(endMin - startMin);
  if (presetId !== null) {
    node.style.background = presetColor(presetId);
  }
  return node;
}

function handle(slot, index) {
  const node = element("button", "handle");
  node.type = "button";
  node.dataset.index = index;
  node.dataset.time = minutesToTime(slot.startMin);
  node.style.left = percent(slot.startMin);
  node.classList.toggle("selected", selected !== null && selected.slot === slot);
  node.setAttribute("aria-label", `${minutesToTime(slot.startMin)}, ${presetName(slot.presetId)}`);
  return node;
}

function renderBar(day) {
  const { bar, segments, now } = dayRows[day];
  const slots = scheduleDraft[day];
  const parts = [];
  let start = 0;
  let presetId = carriedPresetId(day);
  for (const slot of slots) {
    if (slot.startMin > start) {
      parts.push(segment(start, slot.startMin, presetId));
    }
    start = slot.startMin;
    presetId = slot.presetId;
  }
  parts.push(segment(start, MINUTES_PER_DAY, presetId));
  segments.replaceChildren(...parts);
  bar.replaceChildren(segments, ...slots.map(handle), now);
}

function timeEditor(day, slot) {
  const input = element("input");
  input.type = "time";
  input.required = true;
  input.value = minutesToTime(slot.startMin);
  input.setAttribute("aria-label", "Start time");
  input.addEventListener("change", () => {
    if (!input.value) {
      return;
    }
    const minute = timeToMinutes(input.value);
    if (scheduleDraft[day].some((other) => other !== slot && other.startMin === minute)) {
      showMessage($("schedule-message"), "Another slot already starts at that time.", "error");
      input.value = minutesToTime(slot.startMin);
      return;
    }
    slot.startMin = minute;
    markScheduleDirty();
    renderSchedule();
  });
  return input;
}

function presetChoice(slot) {
  const group = element("div", "choice");
  for (const preset of presets) {
    const chip = button("chip", preset.name, undefined, () => {
      slot.presetId = preset.id;
      markScheduleDirty();
      renderSchedule();
    });
    chip.style.setProperty("--preset-color", presetColor(preset.id));
    chip.setAttribute("aria-pressed", String(slot.presetId === preset.id));
    group.append(chip);
  }
  return group;
}

function renderEditor(day) {
  const { editor } = dayRows[day];
  editor.hidden = selected === null || selected.day !== day;
  if (editor.hidden) {
    editor.replaceChildren();
    return;
  }

  const { slot } = selected;
  const remove = button("remove", "×", "Remove slot", () => removeSlot(day, slot));
  editor.replaceChildren(timeEditor(day, slot), presetChoice(slot), remove);
}

/** Sorts every day first: a day's colour at midnight depends on the days before it. */
function renderSchedule() {
  dayRows.forEach((_, day) => sortDay(day));
  dayRows.forEach((_, day) => {
    renderBar(day);
    renderEditor(day);
  });
  updateNowMarker();
}

/** Device-local weekday (0 is Monday) and minute, read from the state's ISO time. */
function deviceNow() {
  if (!lastState || !lastState.time) {
    return null;
  }
  const time = lastState.time;
  const weekday = (new Date(`${time.substring(0, 10)}T00:00:00Z`).getUTCDay() + 6) % 7;
  const minute = Number(time.substring(11, 13)) * 60 + Number(time.substring(14, 16));
  return { weekday, minute };
}

function updateNowMarker() {
  const now = deviceNow();
  dayRows.forEach((row, day) => {
    row.now.hidden = now === null || now.weekday !== day;
    if (!row.now.hidden) {
      row.now.style.left = percent(now.minute);
    }
  });
}

function select(day, slot) {
  selected = slot === null ? null : { day, slot };
  renderSchedule();
}

function toggleSelect(day, slot) {
  select(day, selected !== null && selected.slot === slot ? null : slot);
}

function addSlotAt(day, minute) {
  const slots = scheduleDraft[day];
  const existing = slots.find((slot) => slot.startMin === minute);
  if (existing) {
    select(day, existing);
    return;
  }
  if (slots.length >= MAX_SLOTS_PER_DAY) {
    showMessage($("schedule-message"), `At most ${MAX_SLOTS_PER_DAY} slots per day.`, "error");
    return;
  }

  const slot = { startMin: minute, presetId: nextPresetId(presetIdAt(day, minute)) };
  slots.push(slot);
  markScheduleDirty();
  select(day, slot);
}

/**
 * Dragging stops one snap step short of the neighbours, so starts stay unique.
 * Returns whether the slot moved; the caller renders.
 */
function moveSlot(day, slot, minute) {
  const slots = sortDay(day);
  const index = slots.indexOf(slot);
  const low = index > 0 ? slots[index - 1].startMin + SNAP_MIN : 0;
  const high =
    index < slots.length - 1 ? slots[index + 1].startMin - SNAP_MIN : MINUTES_PER_DAY - SNAP_MIN;
  const clamped = Math.min(Math.max(minute, low), high);
  if (low > high || clamped === slot.startMin) {
    return false;
  }
  slot.startMin = clamped;
  markScheduleDirty();
  return true;
}

function removeSlot(day, slot) {
  scheduleDraft[day].splice(scheduleDraft[day].indexOf(slot), 1);
  selected = null;
  markScheduleDirty();
  renderSchedule();
}

function slotFromHandle(day, target) {
  const node = target.closest(".handle");
  return node ? scheduleDraft[day][Number(node.dataset.index)] : null;
}

// The pointer is captured by the bar, which survives re-renders; handles do not.
function bindBar(bar, day) {
  bar.addEventListener("pointerdown", (event) => {
    drag = { slot: slotFromHandle(day, event.target), x: event.clientX, moved: false };
    bar.setPointerCapture(event.pointerId);
  });
  bar.addEventListener("pointermove", (event) => {
    if (!drag || !drag.slot) {
      return;
    }
    if (!drag.moved && Math.abs(event.clientX - drag.x) < 4) {
      return;
    }
    const firstMove = !drag.moved;
    if (firstMove) {
      drag.moved = true;
      selected = { day, slot: drag.slot };
    }
    if (moveSlot(day, drag.slot, snap(minuteAt(bar, event.clientX))) || firstMove) {
      renderSchedule();
    }
  });
  bar.addEventListener("pointerup", (event) => {
    if (!drag) {
      return;
    }
    const { slot, moved, x } = drag;
    drag = null;
    if (slot && !moved) {
      toggleSelect(day, slot);
    } else if (!slot && Math.abs(event.clientX - x) < 6) {
      addSlotAt(day, Math.min(snap(minuteAt(bar, event.clientX)), MINUTES_PER_DAY - SNAP_MIN));
    }
  });
  bar.addEventListener("pointercancel", () => {
    drag = null;
  });

  // Keyboard: Enter/Space selects, arrows move by one snap step, Delete removes.
  bar.addEventListener("click", (event) => {
    const slot = slotFromHandle(day, event.target);
    if (slot && event.detail === 0) {
      toggleSelect(day, slot);
    }
  });
  bar.addEventListener("keydown", (event) => {
    const slot = slotFromHandle(day, event.target);
    if (!slot) {
      return;
    }
    if (event.key === "ArrowLeft" || event.key === "ArrowRight") {
      event.preventDefault();
      selected = { day, slot };
      moveSlot(day, slot, slot.startMin + (event.key === "ArrowLeft" ? -SNAP_MIN : SNAP_MIN));
      renderSchedule();
      bar.querySelector(".handle.selected").focus();
    } else if (event.key === "Delete" || event.key === "Backspace") {
      removeSlot(day, slot);
    }
  });
}

function dayRow(day) {
  const row = element("div", "day-row");
  const bar = element("div", "bar");
  const editor = element("div", "editor");
  bar.setAttribute("aria-label", `${DAY_NAMES[day]} timeline`);
  bindBar(bar, day);
  row.append(element("span", "day-name", SHORT_DAY_NAMES[day]), bar, editor);
  dayRows[day] = { bar, editor, segments: element("div", "segments"), now: element("div", "now") };
  return row;
}

function renderDays() {
  dayRows = [];
  $("days").replaceChildren(...DAY_NAMES.map((_, day) => dayRow(day)));
  renderSchedule();
}

function markScheduleDirty() {
  scheduleDirty = true;
  $("save-schedule").disabled = false;
  showMessage($("schedule-message"), "Unsaved changes.");
}

async function loadSchedule() {
  const [loadedPresets, schedule, settings] = await Promise.all([
    api("GET", "/api/presets"),
    api("GET", "/api/schedule"),
    api("GET", "/api/settings"),
  ]);
  presets = loadedPresets;
  tempBounds = { min: settings.minTempX10, max: settings.maxTempX10 };
  scheduleDraft = schedule.days;
  scheduleDirty = false;
  selected = null;
  $("save-schedule").disabled = true;
  renderPresets();
  renderDays();
}

async function saveSchedule() {
  const message = $("schedule-message");
  try {
    const schedule = await api("PUT", "/api/schedule", { days: scheduleDraft });
    scheduleDraft = schedule.days;
    scheduleDirty = false;
    selected = null;
    $("save-schedule").disabled = true;
    renderSchedule();
    showMessage(message, "Saved.", "ok");
    await context.refreshState();
  } catch (error) {
    showMessage(message, error.message, "error");
  }
}

export const scheduleView = {
  html,

  init(appContext) {
    context = appContext;
    $("save-schedule").addEventListener("click", saveSchedule);
  },

  /** Unsaved edits survive leaving the tab and coming back. */
  async open() {
    showMessage($("presets-message"), "");
    if (scheduleDirty) {
      return;
    }
    showMessage($("schedule-message"), "");
    await loadSchedule();
  },

  async onConfigChanged() {
    if (!scheduleDirty) {
      await loadSchedule();
    }
  },

  onState(state) {
    lastState = state;
    if (dayRows.length > 0) {
      updateNowMarker();
    }
  },
};
