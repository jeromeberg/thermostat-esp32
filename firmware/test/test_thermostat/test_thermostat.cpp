#include <math.h>
#include <string.h>
#include <unity.h>

#include "thermostat.h"

void setUp() {}

void tearDown() {}

/** Monday 12:00, at an arbitrary Unix time. */
static const LocalTime NOW = {1000000, 0, 12 * 60, 0};

/** Time is not valid, so Auto mode falls back to frost. */
static Thermostat thermostatWithMode(Mode mode) {
    Thermostat thermostat = {defaultSettings(), defaultSchedule(), {}};
    thermostat.settings.mode = mode;
    return thermostat;
}

static void test_defaults_are_valid() {
    TEST_ASSERT_TRUE(isValidSettings(defaultSettings()));
}

static void test_target_off_is_frost() {
    Thermostat thermostat = thermostatWithMode(Mode::Off);
    TEST_ASSERT_EQUAL_INT16(70, computeTarget(thermostat, NOW));
}

static void test_target_manual_is_manual_temp() {
    Thermostat thermostat = thermostatWithMode(Mode::Manual);
    TEST_ASSERT_EQUAL_INT16(190, computeTarget(thermostat, NOW));
}

static void test_target_away_is_away_temp() {
    Thermostat thermostat = thermostatWithMode(Mode::Away);
    TEST_ASSERT_EQUAL_INT16(160, computeTarget(thermostat, NOW));
}

static void test_target_auto_without_time_falls_back_to_frost() {
    Thermostat thermostat = thermostatWithMode(Mode::Auto);
    TEST_ASSERT_EQUAL_INT16(70, computeTarget(thermostat, NOW));
}

static void test_target_is_clamped_to_bounds() {
    Thermostat thermostat = thermostatWithMode(Mode::Manual);
    thermostat.settings.manualTempX10 = 400;
    TEST_ASSERT_EQUAL_INT16(280, computeTarget(thermostat, NOW));
    thermostat.settings.mode = Mode::Off;
    thermostat.settings.frostTempX10 = 20;
    TEST_ASSERT_EQUAL_INT16(50, computeTarget(thermostat, NOW));
}

static void test_round_to_step() {
    TEST_ASSERT_EQUAL_INT16(200, roundToStep(200));
    TEST_ASSERT_EQUAL_INT16(200, roundToStep(201));
    TEST_ASSERT_EQUAL_INT16(200, roundToStep(202));
    TEST_ASSERT_EQUAL_INT16(205, roundToStep(203));
    TEST_ASSERT_EQUAL_INT16(205, roundToStep(207));
    TEST_ASSERT_EQUAL_INT16(210, roundToStep(208));
    TEST_ASSERT_EQUAL_INT16(-5, roundToStep(-3));
    TEST_ASSERT_EQUAL_INT16(0, roundToStep(-2));
}

static void test_clamp_target() {
    Settings settings = defaultSettings();
    TEST_ASSERT_EQUAL_INT16(50, clampTarget(10, settings));
    TEST_ASSERT_EQUAL_INT16(280, clampTarget(300, settings));
    TEST_ASSERT_EQUAL_INT16(215, clampTarget(215, settings));
}

static void test_normalize_target_rounds_then_clamps() {
    Settings settings = defaultSettings();
    TEST_ASSERT_EQUAL_INT16(205, normalizeTarget(204, settings));
    TEST_ASSERT_EQUAL_INT16(280, normalizeTarget(299, settings));
    TEST_ASSERT_EQUAL_INT16(50, normalizeTarget(12, settings));
}

static void test_to_x10_rounds() {
    TEST_ASSERT_EQUAL_INT16(205, toX10(20.5f));
    TEST_ASSERT_EQUAL_INT16(201, toX10(20.06f));
    TEST_ASSERT_EQUAL_INT16(200, toX10(20.04f));
    TEST_ASSERT_EQUAL_INT16(-15, toX10(-1.5f));
}

static void test_heating_turns_on_at_lower_threshold() {
    TEST_ASSERT_TRUE(computeHeating(false, true, 197, 200, 3));
    TEST_ASSERT_FALSE(computeHeating(false, true, 198, 200, 3));
}

static void test_heating_turns_off_at_upper_threshold() {
    TEST_ASSERT_FALSE(computeHeating(true, true, 203, 200, 3));
    TEST_ASSERT_TRUE(computeHeating(true, true, 202, 200, 3));
}

static void test_heating_keeps_previous_value_in_dead_band() {
    TEST_ASSERT_TRUE(computeHeating(true, true, 200, 200, 3));
    TEST_ASSERT_FALSE(computeHeating(false, true, 200, 200, 3));
}

static void test_heating_off_on_sensor_error() {
    TEST_ASSERT_FALSE(computeHeating(true, false, 100, 200, 3));
}

static void test_refresh_state_sets_target_and_heating() {
    Thermostat thermostat = thermostatWithMode(Mode::Manual);
    applySensorReading(thermostat, {18.0f, 40.0f, true});
    refreshState(thermostat, NOW);
    TEST_ASSERT_EQUAL_INT16(190, thermostat.state.effectiveTargetX10);
    TEST_ASSERT_TRUE(thermostat.state.heating);
}

static void test_refresh_state_no_heating_on_sensor_error() {
    Thermostat thermostat = thermostatWithMode(Mode::Manual);
    applySensorReading(thermostat, {18.0f, 40.0f, true});
    refreshState(thermostat, NOW);
    applySensorReading(thermostat, {NAN, NAN, false});
    refreshState(thermostat, NOW);
    TEST_ASSERT_FALSE(thermostat.state.heating);
}

static void test_sensor_offset_is_applied() {
    Thermostat thermostat = thermostatWithMode(Mode::Manual);
    thermostat.settings.sensorOffsetX10 = -15;
    applySensorReading(thermostat, {21.0f, 50.0f, true});
    TEST_ASSERT_EQUAL_INT16(195, thermostat.state.currentTempX10);
    TEST_ASSERT_TRUE(thermostat.state.sensorOk);
}

static void test_humidity_is_rounded() {
    Thermostat thermostat = thermostatWithMode(Mode::Manual);
    applySensorReading(thermostat, {21.0f, 45.6f, true});
    TEST_ASSERT_EQUAL_UINT8(46, thermostat.state.humidity);
}

static void test_failed_reading_clears_sensor_ok() {
    Thermostat thermostat = thermostatWithMode(Mode::Manual);
    applySensorReading(thermostat, {21.0f, 50.0f, true});
    applySensorReading(thermostat, {NAN, NAN, false});
    TEST_ASSERT_FALSE(thermostat.state.sensorOk);
}

static void test_errors_no_time_only_in_auto() {
    Thermostat thermostat = thermostatWithMode(Mode::Auto);
    thermostat.state.sensorOk = true;
    TEST_ASSERT_EQUAL_UINT8(ERROR_NO_TIME, computeErrors(thermostat));
    thermostat.settings.mode = Mode::Manual;
    TEST_ASSERT_EQUAL_UINT8(0, computeErrors(thermostat));
}

static void test_errors_sensor() {
    Thermostat thermostat = thermostatWithMode(Mode::Manual);
    thermostat.state.timeValid = true;
    TEST_ASSERT_EQUAL_UINT8(ERROR_SENSOR, computeErrors(thermostat));
}

static void test_step_target_in_manual() {
    Thermostat thermostat = thermostatWithMode(Mode::Manual);
    TEST_ASSERT_EQUAL(TargetResult::SettingChanged,
                      stepTarget(thermostat, NOW, 1));
    TEST_ASSERT_EQUAL_INT16(195, thermostat.settings.manualTempX10);
    TEST_ASSERT_EQUAL(TargetResult::SettingChanged,
                      stepTarget(thermostat, NOW, -1));
    TEST_ASSERT_EQUAL(TargetResult::SettingChanged,
                      stepTarget(thermostat, NOW, -1));
    TEST_ASSERT_EQUAL_INT16(185, thermostat.settings.manualTempX10);
}

static void test_step_target_stops_at_bounds() {
    Thermostat thermostat = thermostatWithMode(Mode::Manual);
    thermostat.settings.manualTempX10 = 280;
    TEST_ASSERT_EQUAL(TargetResult::Rejected, stepTarget(thermostat, NOW, 1));
    TEST_ASSERT_EQUAL_INT16(280, thermostat.settings.manualTempX10);
    thermostat.settings.manualTempX10 = 50;
    TEST_ASSERT_EQUAL(TargetResult::Rejected, stepTarget(thermostat, NOW, -1));
    TEST_ASSERT_EQUAL_INT16(50, thermostat.settings.manualTempX10);
}

static void test_step_target_ignored_in_off_away_and_auto_without_time() {
    Mode modes[] = {Mode::Off, Mode::Away, Mode::Auto};
    for (Mode mode : modes) {
        Thermostat thermostat = thermostatWithMode(mode);
        TEST_ASSERT_EQUAL(TargetResult::Rejected,
                          stepTarget(thermostat, NOW, 1));
        TEST_ASSERT_EQUAL_INT16(190, thermostat.settings.manualTempX10);
        TEST_ASSERT_FALSE(thermostat.state.overrideActive);
    }
}

static void test_set_target_in_manual_rounds_and_clamps() {
    Thermostat thermostat = thermostatWithMode(Mode::Manual);
    TEST_ASSERT_EQUAL(TargetResult::SettingChanged,
                      setTarget(thermostat, NOW, 213));
    TEST_ASSERT_EQUAL_INT16(215, thermostat.settings.manualTempX10);
    TEST_ASSERT_EQUAL(TargetResult::SettingChanged,
                      setTarget(thermostat, NOW, 500));
    TEST_ASSERT_EQUAL_INT16(280, thermostat.settings.manualTempX10);
}

static void test_set_target_not_allowed_in_off_away_and_auto_without_time() {
    Mode modes[] = {Mode::Off, Mode::Away, Mode::Auto};
    for (Mode mode : modes) {
        Thermostat thermostat = thermostatWithMode(mode);
        TEST_ASSERT_EQUAL(TargetResult::Rejected,
                          setTarget(thermostat, NOW, 200));
        TEST_ASSERT_EQUAL_INT16(190, thermostat.settings.manualTempX10);
    }
}

static void test_set_mode_reports_change() {
    Thermostat thermostat = thermostatWithMode(Mode::Auto);
    TEST_ASSERT_FALSE(setMode(thermostat, Mode::Auto));
    TEST_ASSERT_TRUE(setMode(thermostat, Mode::Away));
    TEST_ASSERT_EQUAL(Mode::Away, thermostat.settings.mode);
}

static void test_hostname_validation() {
    TEST_ASSERT_TRUE(isValidHostname("thermostat"));
    TEST_ASSERT_TRUE(isValidHostname("living-room-2"));
    TEST_ASSERT_TRUE(isValidHostname("a"));
    TEST_ASSERT_TRUE(isValidHostname("abcdefghijklmnopqrstuvwxyz01234"));
    TEST_ASSERT_FALSE(isValidHostname("abcdefghijklmnopqrstuvwxyz012345"));
    TEST_ASSERT_FALSE(isValidHostname(""));
    TEST_ASSERT_FALSE(isValidHostname("-start"));
    TEST_ASSERT_FALSE(isValidHostname("end-"));
    TEST_ASSERT_FALSE(isValidHostname("under_score"));
    TEST_ASSERT_FALSE(isValidHostname("has space"));
    TEST_ASSERT_FALSE(isValidHostname(nullptr));
}

static void test_settings_validation() {
    Settings settings = defaultSettings();
    settings.minTempX10 = 280;
    TEST_ASSERT_FALSE(isValidSettings(settings));

    settings = defaultSettings();
    settings.awayTempX10 = 300;
    TEST_ASSERT_FALSE(isValidSettings(settings));

    settings = defaultSettings();
    settings.frostTempX10 = 40;
    TEST_ASSERT_FALSE(isValidSettings(settings));

    settings = defaultSettings();
    settings.hysteresisX10 = -1;
    TEST_ASSERT_FALSE(isValidSettings(settings));

    settings = defaultSettings();
    strcpy(settings.deviceName, "bad name");
    TEST_ASSERT_FALSE(isValidSettings(settings));

    settings = defaultSettings();
    settings.mode = static_cast<Mode>(7);
    TEST_ASSERT_FALSE(isValidSettings(settings));
}

static void test_settings_error_messages() {
    Settings settings = defaultSettings();
    TEST_ASSERT_NULL(settingsError(settings));

    settings.maxTempX10 = 50;
    TEST_ASSERT_EQUAL_STRING("minTempX10 must be lower than maxTempX10",
                             settingsError(settings));

    settings = defaultSettings();
    settings.frostTempX10 = 20;
    TEST_ASSERT_EQUAL_STRING("frostTempX10 must be between min and max",
                             settingsError(settings));
}

static void test_mode_names_round_trip() {
    Mode modes[] = {Mode::Off, Mode::Auto, Mode::Manual, Mode::Away};
    for (Mode mode : modes) {
        Mode parsed = Mode::Off;
        TEST_ASSERT_TRUE(parseMode(modeName(mode), parsed));
        TEST_ASSERT_EQUAL(mode, parsed);
    }
    TEST_ASSERT_EQUAL_STRING("auto", modeName(Mode::Auto));
}

static void test_parse_mode_rejects_unknown() {
    Mode mode = Mode::Away;
    TEST_ASSERT_FALSE(parseMode("heat", mode));
    TEST_ASSERT_FALSE(parseMode("", mode));
    TEST_ASSERT_FALSE(parseMode(nullptr, mode));
    TEST_ASSERT_EQUAL(Mode::Away, mode);
}

static void test_ha_mode_and_preset_for_each_mode() {
    TEST_ASSERT_EQUAL_STRING("off", haHvacMode(Mode::Off));
    TEST_ASSERT_EQUAL_STRING("auto", haHvacMode(Mode::Auto));
    TEST_ASSERT_EQUAL_STRING("heat", haHvacMode(Mode::Manual));
    TEST_ASSERT_EQUAL_STRING("heat", haHvacMode(Mode::Away));
    TEST_ASSERT_EQUAL_STRING("none", haPreset(Mode::Off));
    TEST_ASSERT_EQUAL_STRING("none", haPreset(Mode::Auto));
    TEST_ASSERT_EQUAL_STRING("none", haPreset(Mode::Manual));
    TEST_ASSERT_EQUAL_STRING("away", haPreset(Mode::Away));
}

static void test_mode_from_ha_hvac() {
    Mode mode = Mode::Away;
    TEST_ASSERT_TRUE(modeFromHaHvac("off", mode));
    TEST_ASSERT_EQUAL(Mode::Off, mode);
    TEST_ASSERT_TRUE(modeFromHaHvac("auto", mode));
    TEST_ASSERT_EQUAL(Mode::Auto, mode);
    TEST_ASSERT_TRUE(modeFromHaHvac("heat", mode));
    TEST_ASSERT_EQUAL(Mode::Manual, mode);

    mode = Mode::Away;
    TEST_ASSERT_FALSE(modeFromHaHvac("cool", mode));
    TEST_ASSERT_FALSE(modeFromHaHvac(nullptr, mode));
    TEST_ASSERT_EQUAL(Mode::Away, mode);
}

static void test_mode_from_ha_preset() {
    const Mode modes[] = {Mode::Off, Mode::Auto, Mode::Manual, Mode::Away};
    for (Mode current : modes) {
        Mode mode = current;
        TEST_ASSERT_TRUE(modeFromHaPreset(current, "away", mode));
        TEST_ASSERT_EQUAL(Mode::Away, mode);

        TEST_ASSERT_TRUE(modeFromHaPreset(current, "none", mode));
        TEST_ASSERT_EQUAL(current == Mode::Away ? Mode::Auto : current, mode);

        TEST_ASSERT_FALSE(modeFromHaPreset(current, "eco", mode));
        TEST_ASSERT_FALSE(modeFromHaPreset(current, nullptr, mode));
    }
}

static void test_relay_follows_demand_after_min_cycle() {
    TEST_ASSERT_TRUE(computeRelay(false, true, MIN_RELAY_CYCLE_MS));
    TEST_ASSERT_FALSE(computeRelay(true, false, MIN_RELAY_CYCLE_MS));
}

static void test_relay_holds_state_within_min_cycle() {
    TEST_ASSERT_FALSE(computeRelay(false, true, MIN_RELAY_CYCLE_MS - 1));
    TEST_ASSERT_TRUE(computeRelay(true, false, MIN_RELAY_CYCLE_MS - 1));
}

static void test_relay_unchanged_when_demand_matches() {
    TEST_ASSERT_TRUE(computeRelay(true, true, 0));
    TEST_ASSERT_FALSE(computeRelay(false, false, 0));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_defaults_are_valid);
    RUN_TEST(test_target_off_is_frost);
    RUN_TEST(test_target_manual_is_manual_temp);
    RUN_TEST(test_target_away_is_away_temp);
    RUN_TEST(test_target_auto_without_time_falls_back_to_frost);
    RUN_TEST(test_target_is_clamped_to_bounds);
    RUN_TEST(test_round_to_step);
    RUN_TEST(test_clamp_target);
    RUN_TEST(test_normalize_target_rounds_then_clamps);
    RUN_TEST(test_to_x10_rounds);
    RUN_TEST(test_heating_turns_on_at_lower_threshold);
    RUN_TEST(test_heating_turns_off_at_upper_threshold);
    RUN_TEST(test_heating_keeps_previous_value_in_dead_band);
    RUN_TEST(test_heating_off_on_sensor_error);
    RUN_TEST(test_relay_follows_demand_after_min_cycle);
    RUN_TEST(test_relay_holds_state_within_min_cycle);
    RUN_TEST(test_relay_unchanged_when_demand_matches);
    RUN_TEST(test_refresh_state_sets_target_and_heating);
    RUN_TEST(test_refresh_state_no_heating_on_sensor_error);
    RUN_TEST(test_sensor_offset_is_applied);
    RUN_TEST(test_humidity_is_rounded);
    RUN_TEST(test_failed_reading_clears_sensor_ok);
    RUN_TEST(test_errors_no_time_only_in_auto);
    RUN_TEST(test_errors_sensor);
    RUN_TEST(test_step_target_in_manual);
    RUN_TEST(test_step_target_stops_at_bounds);
    RUN_TEST(test_step_target_ignored_in_off_away_and_auto_without_time);
    RUN_TEST(test_set_target_in_manual_rounds_and_clamps);
    RUN_TEST(test_set_target_not_allowed_in_off_away_and_auto_without_time);
    RUN_TEST(test_set_mode_reports_change);
    RUN_TEST(test_hostname_validation);
    RUN_TEST(test_settings_validation);
    RUN_TEST(test_settings_error_messages);
    RUN_TEST(test_mode_names_round_trip);
    RUN_TEST(test_parse_mode_rejects_unknown);
    RUN_TEST(test_ha_mode_and_preset_for_each_mode);
    RUN_TEST(test_mode_from_ha_hvac);
    RUN_TEST(test_mode_from_ha_preset);
    return UNITY_END();
}
