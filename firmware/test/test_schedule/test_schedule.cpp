#include <unity.h>

#include "thermostat.h"

void setUp() {}

void tearDown() {}

/** Unix time of an arbitrary Monday 00:00 used as the week start. */
static constexpr uint32_t WEEK_START = 1000000;

static constexpr uint8_t MON = 0;
static constexpr uint8_t WED = 2;
static constexpr uint8_t FRI = 4;
static constexpr uint8_t SUN = 6;

static LocalTime at(uint8_t weekday, uint8_t hour, uint8_t minute,
                    uint8_t second = 0) {
    uint16_t minuteOfDay = hour * 60 + minute;
    uint32_t unix =
        WEEK_START + (weekday * MINUTES_PER_DAY + minuteOfDay) * 60 + second;
    return {unix, weekday, minuteOfDay, second};
}

/** Auto mode with a valid clock and sensor. */
static Thermostat autoThermostat() {
    Thermostat thermostat = {defaultSettings(), defaultSchedule(), {}};
    thermostat.settings.mode = Mode::Auto;
    thermostat.state.timeValid = true;
    thermostat.state.sensorOk = true;
    return thermostat;
}

static Schedule emptySchedule() {
    Schedule schedule = defaultSchedule();
    for (uint8_t day = 0; day < DAYS_PER_WEEK; day++) {
        schedule.slotCount[day] = 0;
    }
    return schedule;
}

static Schedule wednesdayOnlySchedule() {
    Schedule schedule = emptySchedule();
    schedule.slots[WED][0] = {8 * 60, PRESET_DAY};
    schedule.slotCount[WED] = 1;
    return schedule;
}

static void test_default_schedule_is_valid() {
    TEST_ASSERT_NULL(scheduleError(defaultSchedule()));
}

static void test_active_slot_today() {
    Schedule schedule = defaultSchedule();
    const Slot* slot = findActiveSlot(schedule, MON, 12 * 60);
    TEST_ASSERT_EQUAL_UINT16(420, slot->startMin);
    TEST_ASSERT_EQUAL_UINT8(PRESET_DAY, slot->presetId);
}

static void test_active_slot_starts_at_its_minute() {
    Schedule schedule = defaultSchedule();
    TEST_ASSERT_EQUAL_UINT16(420, findActiveSlot(schedule, MON, 420)->startMin);
}

static void test_active_slot_looks_back_to_previous_day() {
    Schedule schedule = defaultSchedule();
    const Slot* slot = findActiveSlot(schedule, MON, 6 * 60);
    TEST_ASSERT_EQUAL_UINT16(1320, slot->startMin);
    TEST_ASSERT_EQUAL_UINT8(PRESET_NIGHT, slot->presetId);
}

static void test_active_slot_looks_back_several_days() {
    Schedule schedule = wednesdayOnlySchedule();
    const Slot* slot = findActiveSlot(schedule, FRI, 10 * 60);
    TEST_ASSERT_EQUAL_PTR(&schedule.slots[WED][0], slot);
}

static void test_active_slot_wraps_to_same_day_last_week() {
    Schedule schedule = wednesdayOnlySchedule();
    TEST_ASSERT_EQUAL_PTR(&schedule.slots[WED][0],
                          findActiveSlot(schedule, WED, 7 * 60));
}

static void test_active_slot_none_when_empty() {
    Schedule schedule = emptySchedule();
    TEST_ASSERT_NULL(findActiveSlot(schedule, MON, 600));
}

static void test_minutes_until_next_slot() {
    Schedule schedule = defaultSchedule();
    TEST_ASSERT_EQUAL_UINT32(600, minutesUntilNextSlot(schedule, MON, 12 * 60));
    TEST_ASSERT_EQUAL_UINT32(480, minutesUntilNextSlot(schedule, MON, 23 * 60));
    TEST_ASSERT_EQUAL_UINT32(900, minutesUntilNextSlot(schedule, MON, 420));
}

static void test_minutes_until_next_slot_wraps_a_week() {
    Schedule schedule = wednesdayOnlySchedule();
    TEST_ASSERT_EQUAL_UINT32(7 * 1440 - 60,
                             minutesUntilNextSlot(schedule, WED, 9 * 60));
    TEST_ASSERT_EQUAL_UINT32(0, minutesUntilNextSlot(emptySchedule(), WED, 0));
}

static void test_next_slot_start_is_on_the_minute() {
    Schedule schedule = defaultSchedule();
    TEST_ASSERT_EQUAL_UINT32(at(MON, 22, 0).unix,
                             nextSlotStart(schedule, at(MON, 12, 0, 30)));
    TEST_ASSERT_EQUAL_UINT32(at(SUN, 7, 0).unix,
                             nextSlotStart(schedule, at(SUN, 0, 5)));
}

static void test_auto_target_follows_active_slot() {
    Thermostat thermostat = autoThermostat();
    TEST_ASSERT_EQUAL_INT16(190, computeTarget(thermostat, at(MON, 12, 0)));
    TEST_ASSERT_EQUAL_INT16(170, computeTarget(thermostat, at(MON, 23, 0)));
    TEST_ASSERT_EQUAL_INT16(170, computeTarget(thermostat, at(MON, 6, 59)));
}

static void test_auto_preset_is_clamped() {
    Thermostat thermostat = autoThermostat();
    thermostat.schedule.presets[PRESET_DAY].tempX10 = 300;
    TEST_ASSERT_EQUAL_INT16(280, computeTarget(thermostat, at(MON, 12, 0)));
}

static void test_auto_empty_schedule_falls_back_to_frost() {
    Thermostat thermostat = autoThermostat();
    thermostat.schedule = emptySchedule();
    TEST_ASSERT_EQUAL_INT16(70, computeTarget(thermostat, at(MON, 12, 0)));
    TEST_ASSERT_EQUAL_UINT8(ERROR_SCHEDULE_EMPTY, computeErrors(thermostat));
}

static void test_auto_empty_schedule_refuses_target_changes() {
    Thermostat thermostat = autoThermostat();
    thermostat.schedule = emptySchedule();
    TEST_ASSERT_EQUAL(TargetResult::Rejected,
                      stepTarget(thermostat, at(MON, 12, 0), 1));
    TEST_ASSERT_EQUAL(TargetResult::Rejected,
                      setTarget(thermostat, at(MON, 12, 0), 200));
    TEST_ASSERT_FALSE(thermostat.state.overrideActive);
}

static void test_schedule_empty_error_only_in_auto() {
    Thermostat thermostat = autoThermostat();
    thermostat.schedule = emptySchedule();
    thermostat.settings.mode = Mode::Manual;
    TEST_ASSERT_EQUAL_UINT8(0, computeErrors(thermostat));
}

static void test_step_starts_override_from_current_target() {
    Thermostat thermostat = autoThermostat();
    LocalTime now = at(MON, 12, 0);
    TEST_ASSERT_EQUAL(TargetResult::Override, stepTarget(thermostat, now, 1));
    TEST_ASSERT_TRUE(thermostat.state.overrideActive);
    TEST_ASSERT_EQUAL_INT16(195, thermostat.state.overrideTempX10);
    TEST_ASSERT_EQUAL_UINT32(at(MON, 22, 0).unix,
                             thermostat.state.overrideUntil);
    TEST_ASSERT_EQUAL_INT16(195, computeTarget(thermostat, now));
}

static void test_step_moves_existing_override() {
    Thermostat thermostat = autoThermostat();
    LocalTime now = at(MON, 12, 0);
    stepTarget(thermostat, now, 1);
    stepTarget(thermostat, now, 1);
    TEST_ASSERT_EQUAL_INT16(200, thermostat.state.overrideTempX10);
    stepTarget(thermostat, now, -1);
    TEST_ASSERT_EQUAL_INT16(195, thermostat.state.overrideTempX10);
}

static void test_step_at_bound_starts_no_override() {
    Thermostat thermostat = autoThermostat();
    thermostat.schedule.presets[PRESET_DAY].tempX10 = 280;
    TEST_ASSERT_EQUAL(TargetResult::Rejected,
                      stepTarget(thermostat, at(MON, 12, 0), 1));
    TEST_ASSERT_FALSE(thermostat.state.overrideActive);
}

static void test_set_target_in_auto_sets_override() {
    Thermostat thermostat = autoThermostat();
    TEST_ASSERT_EQUAL(TargetResult::Override,
                      setTarget(thermostat, at(MON, 12, 0), 213));
    TEST_ASSERT_TRUE(thermostat.state.overrideActive);
    TEST_ASSERT_EQUAL_INT16(215, thermostat.state.overrideTempX10);
    TEST_ASSERT_EQUAL_INT16(190, thermostat.settings.manualTempX10);
}

static void test_override_lasts_until_next_slot() {
    Thermostat thermostat = autoThermostat();
    stepTarget(thermostat, at(MON, 12, 0), 1);

    refreshState(thermostat, at(MON, 21, 59, 59));
    TEST_ASSERT_TRUE(thermostat.state.overrideActive);
    TEST_ASSERT_EQUAL_INT16(195, thermostat.state.effectiveTargetX10);

    refreshState(thermostat, at(MON, 22, 0));
    TEST_ASSERT_FALSE(thermostat.state.overrideActive);
    TEST_ASSERT_EQUAL_INT16(170, thermostat.state.effectiveTargetX10);
}

static void test_override_does_not_expire_without_time() {
    Thermostat thermostat = autoThermostat();
    stepTarget(thermostat, at(MON, 12, 0), 1);
    thermostat.state.timeValid = false;

    refreshState(thermostat, at(MON, 23, 0));
    TEST_ASSERT_TRUE(thermostat.state.overrideActive);
}

static void test_same_mode_keeps_override() {
    Thermostat thermostat = autoThermostat();
    stepTarget(thermostat, at(MON, 12, 0), 1);
    TEST_ASSERT_FALSE(setMode(thermostat, Mode::Auto));
    TEST_ASSERT_TRUE(thermostat.state.overrideActive);
}

static void test_mode_change_clears_override() {
    Thermostat thermostat = autoThermostat();
    stepTarget(thermostat, at(MON, 12, 0), 1);
    setMode(thermostat, Mode::Manual);
    TEST_ASSERT_FALSE(thermostat.state.overrideActive);
    setMode(thermostat, Mode::Auto);
    TEST_ASSERT_EQUAL_INT16(190, computeTarget(thermostat, at(MON, 12, 0)));
}

static void test_schedule_edit_keeps_override_and_moves_its_end() {
    Thermostat thermostat = autoThermostat();
    LocalTime now = at(MON, 12, 0);
    stepTarget(thermostat, now, 1);

    thermostat.schedule.slots[MON][1].startMin = 20 * 60;
    onScheduleChanged(thermostat, now);

    TEST_ASSERT_TRUE(thermostat.state.overrideActive);
    TEST_ASSERT_EQUAL_INT16(195, thermostat.state.overrideTempX10);
    TEST_ASSERT_EQUAL_UINT32(at(MON, 20, 0).unix,
                             thermostat.state.overrideUntil);
}

static void test_emptied_schedule_clears_override() {
    Thermostat thermostat = autoThermostat();
    LocalTime now = at(MON, 12, 0);
    stepTarget(thermostat, now, 1);

    thermostat.schedule = emptySchedule();
    onScheduleChanged(thermostat, now);
    TEST_ASSERT_FALSE(thermostat.state.overrideActive);
}

static void test_schedule_error_too_many_slots() {
    Schedule schedule = defaultSchedule();
    schedule.slotCount[MON] = MAX_SLOTS_PER_DAY + 1;
    TEST_ASSERT_EQUAL_STRING("at most 6 slots per day",
                             scheduleError(schedule));
}

static void test_schedule_error_start_out_of_range() {
    Schedule schedule = defaultSchedule();
    schedule.slots[MON][1].startMin = MINUTES_PER_DAY;
    TEST_ASSERT_EQUAL_STRING("startMin must be between 0 and 1439",
                             scheduleError(schedule));
}

static void test_schedule_error_duplicate_start() {
    Schedule schedule = defaultSchedule();
    schedule.slots[MON][1].startMin = 420;
    TEST_ASSERT_EQUAL_STRING("startMin must increase within a day",
                             scheduleError(schedule));
}

static void test_schedule_error_unsorted_starts() {
    Schedule schedule = defaultSchedule();
    schedule.slots[MON][1].startMin = 60;
    TEST_ASSERT_EQUAL_STRING("startMin must increase within a day",
                             scheduleError(schedule));
}

static void test_schedule_error_unknown_preset() {
    Schedule schedule = defaultSchedule();
    schedule.slots[FRI][0].presetId = PRESET_COUNT;
    TEST_ASSERT_EQUAL_STRING("unknown presetId", scheduleError(schedule));
}

static void test_sort_schedule_orders_each_day() {
    Schedule schedule = emptySchedule();
    schedule.slots[MON][0] = {1320, PRESET_NIGHT};
    schedule.slots[MON][1] = {420, PRESET_DAY};
    schedule.slots[MON][2] = {720, PRESET_NIGHT};
    schedule.slotCount[MON] = 3;

    sortSchedule(schedule);
    TEST_ASSERT_EQUAL_UINT16(420, schedule.slots[MON][0].startMin);
    TEST_ASSERT_EQUAL_UINT16(720, schedule.slots[MON][1].startMin);
    TEST_ASSERT_EQUAL_UINT16(1320, schedule.slots[MON][2].startMin);
    TEST_ASSERT_NULL(scheduleError(schedule));
}

static void test_clamp_presets_to_new_bounds() {
    Schedule schedule = defaultSchedule();
    Settings settings = defaultSettings();
    TEST_ASSERT_FALSE(clampPresets(schedule, settings));

    settings.minTempX10 = 180;
    TEST_ASSERT_TRUE(clampPresets(schedule, settings));
    TEST_ASSERT_EQUAL_INT16(180, schedule.presets[PRESET_NIGHT].tempX10);
    TEST_ASSERT_EQUAL_INT16(190, schedule.presets[PRESET_DAY].tempX10);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_default_schedule_is_valid);
    RUN_TEST(test_active_slot_today);
    RUN_TEST(test_active_slot_starts_at_its_minute);
    RUN_TEST(test_active_slot_looks_back_to_previous_day);
    RUN_TEST(test_active_slot_looks_back_several_days);
    RUN_TEST(test_active_slot_wraps_to_same_day_last_week);
    RUN_TEST(test_active_slot_none_when_empty);
    RUN_TEST(test_minutes_until_next_slot);
    RUN_TEST(test_minutes_until_next_slot_wraps_a_week);
    RUN_TEST(test_next_slot_start_is_on_the_minute);
    RUN_TEST(test_auto_target_follows_active_slot);
    RUN_TEST(test_auto_preset_is_clamped);
    RUN_TEST(test_auto_empty_schedule_falls_back_to_frost);
    RUN_TEST(test_auto_empty_schedule_refuses_target_changes);
    RUN_TEST(test_schedule_empty_error_only_in_auto);
    RUN_TEST(test_step_starts_override_from_current_target);
    RUN_TEST(test_step_moves_existing_override);
    RUN_TEST(test_step_at_bound_starts_no_override);
    RUN_TEST(test_set_target_in_auto_sets_override);
    RUN_TEST(test_override_lasts_until_next_slot);
    RUN_TEST(test_override_does_not_expire_without_time);
    RUN_TEST(test_same_mode_keeps_override);
    RUN_TEST(test_mode_change_clears_override);
    RUN_TEST(test_schedule_edit_keeps_override_and_moves_its_end);
    RUN_TEST(test_emptied_schedule_clears_override);
    RUN_TEST(test_schedule_error_too_many_slots);
    RUN_TEST(test_schedule_error_start_out_of_range);
    RUN_TEST(test_schedule_error_duplicate_start);
    RUN_TEST(test_schedule_error_unsorted_starts);
    RUN_TEST(test_schedule_error_unknown_preset);
    RUN_TEST(test_sort_schedule_orders_each_day);
    RUN_TEST(test_clamp_presets_to_new_bounds);
    return UNITY_END();
}
