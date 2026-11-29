#include "schedule.h"

#include <stdio.h>

static void setPreset(Preset& preset, const char* name, int16_t tempX10) {
    snprintf(preset.name, sizeof(preset.name), "%s", name);
    preset.tempX10 = tempX10;
}

Schedule defaultSchedule() {
    Schedule schedule = {};
    setPreset(schedule.presets[PRESET_NIGHT], "Night", 170);
    setPreset(schedule.presets[PRESET_DAY], "Day", 190);

    for (uint8_t day = 0; day < DAYS_PER_WEEK; day++) {
        schedule.slots[day][0] = {7 * 60, PRESET_DAY};
        schedule.slots[day][1] = {22 * 60, PRESET_NIGHT};
        schedule.slotCount[day] = 2;
    }
    return schedule;
}

static const char* dayError(const Schedule& schedule, uint8_t day) {
    uint8_t count = schedule.slotCount[day];
    if (count > MAX_SLOTS_PER_DAY) {
        return "at most 6 slots per day";
    }

    for (uint8_t i = 0; i < count; i++) {
        const Slot& slot = schedule.slots[day][i];
        if (slot.startMin >= MINUTES_PER_DAY) {
            return "startMin must be between 0 and 1439";
        }
        if (slot.presetId >= PRESET_COUNT) {
            return "unknown presetId";
        }
        if (i > 0 && slot.startMin <= schedule.slots[day][i - 1].startMin) {
            return "startMin must increase within a day";
        }
    }
    return nullptr;
}

const char* scheduleError(const Schedule& schedule) {
    for (uint8_t day = 0; day < DAYS_PER_WEEK; day++) {
        const char* error = dayError(schedule, day);
        if (error != nullptr) {
            return error;
        }
    }
    return nullptr;
}

static void sortDay(Slot* slots, uint8_t count) {
    for (uint8_t i = 1; i < count; i++) {
        Slot current = slots[i];
        int j = i - 1;
        while (j >= 0 && slots[j].startMin > current.startMin) {
            slots[j + 1] = slots[j];
            j--;
        }
        slots[j + 1] = current;
    }
}

void sortSchedule(Schedule& schedule) {
    for (uint8_t day = 0; day < DAYS_PER_WEEK; day++) {
        uint8_t count = schedule.slotCount[day];
        if (count <= MAX_SLOTS_PER_DAY) {
            sortDay(schedule.slots[day], count);
        }
    }
}

bool isScheduleEmpty(const Schedule& schedule) {
    for (uint8_t day = 0; day < DAYS_PER_WEEK; day++) {
        if (schedule.slotCount[day] > 0) {
            return false;
        }
    }
    return true;
}

static const Slot* latestSlotAtOrBefore(const Schedule& schedule, uint8_t day,
                                        uint16_t minute) {
    const Slot* found = nullptr;
    for (uint8_t i = 0; i < schedule.slotCount[day]; i++) {
        if (schedule.slots[day][i].startMin <= minute) {
            found = &schedule.slots[day][i];
        }
    }
    return found;
}

static const Slot* lastSlotOfDay(const Schedule& schedule, uint8_t day) {
    uint8_t count = schedule.slotCount[day];
    return count > 0 ? &schedule.slots[day][count - 1] : nullptr;
}

const Slot* findActiveSlot(const Schedule& schedule, uint8_t weekday,
                           uint16_t minute) {
    const Slot* today = latestSlotAtOrBefore(schedule, weekday, minute);
    if (today != nullptr) {
        return today;
    }

    // Going back 7 days ends on today one week ago, so its later slots count.
    for (uint8_t back = 1; back <= DAYS_PER_WEEK; back++) {
        uint8_t day = (weekday + DAYS_PER_WEEK - back) % DAYS_PER_WEEK;
        const Slot* slot = lastSlotOfDay(schedule, day);
        if (slot != nullptr) {
            return slot;
        }
    }
    return nullptr;
}

static const Slot* firstSlotAfter(const Schedule& schedule, uint8_t day,
                                  uint16_t minute) {
    for (uint8_t i = 0; i < schedule.slotCount[day]; i++) {
        if (schedule.slots[day][i].startMin > minute) {
            return &schedule.slots[day][i];
        }
    }
    return nullptr;
}

uint32_t minutesUntilNextSlot(const Schedule& schedule, uint8_t weekday,
                              uint16_t minute) {
    const Slot* today = firstSlotAfter(schedule, weekday, minute);
    if (today != nullptr) {
        return today->startMin - minute;
    }

    // Going forward 7 days ends on today next week, so its earlier slots count.
    for (uint8_t ahead = 1; ahead <= DAYS_PER_WEEK; ahead++) {
        uint8_t day = (weekday + ahead) % DAYS_PER_WEEK;
        if (schedule.slotCount[day] > 0) {
            uint32_t dayStart = static_cast<uint32_t>(ahead) * MINUTES_PER_DAY;
            return dayStart + schedule.slots[day][0].startMin - minute;
        }
    }
    return 0;
}

uint32_t nextSlotStart(const Schedule& schedule, const LocalTime& now) {
    uint32_t minutes = minutesUntilNextSlot(schedule, now.weekday, now.minute);
    if (minutes == 0) {
        return 0;
    }
    uint32_t minuteStart = now.unix - now.second;
    return minuteStart + minutes * 60;
}
