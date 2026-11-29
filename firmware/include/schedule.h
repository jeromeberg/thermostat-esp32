#pragma once

#include <stdint.h>

constexpr uint8_t DAYS_PER_WEEK = 7;
constexpr uint8_t MAX_SLOTS_PER_DAY = 6;
constexpr uint16_t MINUTES_PER_DAY = 1440;
constexpr uint8_t PRESET_COUNT = 2;
constexpr uint8_t PRESET_NIGHT = 0;
constexpr uint8_t PRESET_DAY = 1;
constexpr uint8_t PRESET_NAME_SIZE = 16;

struct Slot {
    uint16_t startMin;
    uint8_t presetId;
};

struct Preset {
    char name[PRESET_NAME_SIZE];
    int16_t tempX10;
};

struct Schedule {
    Preset presets[PRESET_COUNT];
    uint8_t slotCount[DAYS_PER_WEEK];
    Slot slots[DAYS_PER_WEEK][MAX_SLOTS_PER_DAY];
};

struct LocalTime {
    uint32_t unix;
    uint8_t weekday;
    uint16_t minute;
    uint8_t second;
};

Schedule defaultSchedule();

/** Checks count, range, order, duplicates and preset ids. nullptr if valid. */
const char* scheduleError(const Schedule& schedule);

void sortSchedule(Schedule& schedule);
bool isScheduleEmpty(const Schedule& schedule);
const Slot* findActiveSlot(const Schedule& schedule, uint8_t weekday,
                           uint16_t minute);
uint32_t minutesUntilNextSlot(const Schedule& schedule, uint8_t weekday,
                              uint16_t minute);
uint32_t nextSlotStart(const Schedule& schedule, const LocalTime& now);
