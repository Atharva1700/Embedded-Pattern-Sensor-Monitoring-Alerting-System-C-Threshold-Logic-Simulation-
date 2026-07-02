// test_threshold_detector.cpp
// Minimal, dependency-free unit tests for the core C++ threshold logic.
// Each test is tagged with the requirement ID it verifies (see
// docs in README.md's "Requirements" table) so failures are traceable.
//
// This intentionally does not pull in a test framework (Catch2/GTest) to
// keep the embedded-style build free of external dependencies; failures
// print a clear message and the process exits non-zero, which is all
// `ctest` needs.
#include <cmath>
#include <iostream>
#include <string>
#include <vector>

#include "sensor_monitor/alert_manager.hpp"
#include "sensor_monitor/threshold_detector.hpp"

using namespace sensor_monitor;

namespace {

int g_failures = 0;
std::string g_current_test;

void check(bool condition, const std::string& message) {
    if (!condition) {
        std::cerr << "[FAIL] " << g_current_test << ": " << message << "\n";
        ++g_failures;
    }
}

template <typename T>
void checkEqual(const T& actual, const T& expected, const std::string& message) {
    if (!(actual == expected)) {
        std::cerr << "[FAIL] " << g_current_test << ": " << message << "\n";
        ++g_failures;
    }
}

#define TEST(name) g_current_test = name; std::cerr << "[RUN ] " << name << "\n";

ThresholdConfig makeHighSideConfig() {
    ThresholdConfig cfg;
    cfg.sensor_id = "ENG1_OIL_TEMP";
    cfg.description = "Engine 1 Oil Temperature";
    cfg.high_advisory = 110.0;
    cfg.high_caution = 125.0;
    cfg.high_warning = 140.0;
    cfg.hysteresis = 2.0;
    return cfg;
}

ThresholdConfig makeLowSideConfig() {
    ThresholdConfig cfg;
    cfg.sensor_id = "HYD_SYS_PRESS";
    cfg.description = "Hydraulic System Pressure";
    cfg.low_advisory = 2500.0;
    cfg.low_caution = 2200.0;
    cfg.low_warning = 1800.0;
    cfg.hysteresis = 50.0;
    return cfg;
}

// REQ-THR-001: A single sample crossing a high-side threshold produces
// exactly one AlertEvent with the correct previous/new level on that
// same sample (no lag).
void test_req_thr_001_high_side_crossing_detected_immediately() {
    TEST("REQ-THR-001 high-side crossing detected on the crossing sample");
    ThresholdDetector detector(makeHighSideConfig());

    auto e1 = detector.update({0.0, "ENG1_OIL_TEMP", 95.0});
    check(!e1.has_value(), "no event expected below advisory threshold");

    auto e2 = detector.update({1.0, "ENG1_OIL_TEMP", 112.0});
    check(e2.has_value(), "expected event when crossing advisory threshold");
    if (e2) {
        checkEqual(e2->previous_level, AlertLevel::NONE, "previous level should be NONE");
        checkEqual(e2->new_level, AlertLevel::ADVISORY, "new level should be ADVISORY");
        checkEqual(e2->timestamp, 1.0, "event timestamp should match sample timestamp");
    }
}

// REQ-THR-002: Escalation directly from NONE to WARNING (skipping
// intermediate tiers in a single sample, e.g. a sensor spike) is
// detected in one step with no intermediate events synthesized.
void test_req_thr_002_multi_level_escalation_in_one_sample() {
    TEST("REQ-THR-002 multi-level escalation collapses to a single event");
    ThresholdDetector detector(makeHighSideConfig());
    auto e = detector.update({0.0, "ENG1_OIL_TEMP", 150.0});
    check(e.has_value(), "expected an event");
    if (e) {
        checkEqual(e->previous_level, AlertLevel::NONE, "previous level should be NONE");
        checkEqual(e->new_level, AlertLevel::WARNING, "new level should jump straight to WARNING");
    }
}

// REQ-THR-003: Hysteresis prevents chatter -- a value that dips just
// below a threshold but stays within the hysteresis band must NOT
// clear the alert.
void test_req_thr_003_hysteresis_prevents_chatter() {
    TEST("REQ-THR-003 hysteresis band suppresses chatter at the boundary");
    ThresholdDetector detector(makeHighSideConfig());

    detector.update({0.0, "ENG1_OIL_TEMP", 112.0});  // enter ADVISORY (threshold 110)
    checkEqual(detector.currentLevel(), AlertLevel::ADVISORY, "should be in ADVISORY");

    // Dips to 109 -- below the raw 110 threshold, but within the 2.0
    // hysteresis band (exit boundary is 110 - 2.0 = 108). Should NOT clear.
    auto e = detector.update({1.0, "ENG1_OIL_TEMP", 109.0});
    check(!e.has_value(), "small dip within hysteresis band must not produce an event");
    checkEqual(detector.currentLevel(), AlertLevel::ADVISORY, "should still be in ADVISORY");

    // Now genuinely clears below the hysteresis-adjusted exit boundary.
    auto e2 = detector.update({2.0, "ENG1_OIL_TEMP", 107.0});
    check(e2.has_value(), "dip past the hysteresis boundary must produce a clear event");
    if (e2) {
        checkEqual(e2->new_level, AlertLevel::NONE, "should clear to NONE");
    }
}

// REQ-THR-004: A value returning to normal after an alert produces a
// clear (downgrade to NONE) event, and re-crossing later produces a
// fresh alert event (the detector is reusable/repeatable, not latching).
void test_req_thr_004_clear_and_recrossing() {
    TEST("REQ-THR-004 clear event on recovery, re-alert on re-crossing");
    ThresholdDetector detector(makeHighSideConfig());

    detector.update({0.0, "ENG1_OIL_TEMP", 130.0});  // CAUTION
    checkEqual(detector.currentLevel(), AlertLevel::CAUTION, "should be in CAUTION");

    auto clear = detector.update({1.0, "ENG1_OIL_TEMP", 50.0});  // well below all thresholds
    check(clear.has_value(), "expected a clear event");
    if (clear) checkEqual(clear->new_level, AlertLevel::NONE, "should clear fully to NONE");

    auto re_alert = detector.update({2.0, "ENG1_OIL_TEMP", 145.0});  // WARNING
    check(re_alert.has_value(), "expected a fresh alert event on re-crossing");
    if (re_alert) checkEqual(re_alert->new_level, AlertLevel::WARNING, "should re-alert at WARNING");
}

// REQ-THR-005: Low-side thresholds (value falling is unsafe) behave
// symmetrically to high-side thresholds, including hysteresis direction.
void test_req_thr_005_low_side_thresholds_and_hysteresis() {
    TEST("REQ-THR-005 low-side thresholds and hysteresis behave symmetrically");
    ThresholdDetector detector(makeLowSideConfig());

    auto e1 = detector.update({0.0, "HYD_SYS_PRESS", 3000.0});
    check(!e1.has_value(), "no event expected above all low-side thresholds");

    auto e2 = detector.update({1.0, "HYD_SYS_PRESS", 2100.0});  // below 2200 caution
    check(e2.has_value(), "expected event crossing into CAUTION on low side");
    if (e2) checkEqual(e2->new_level, AlertLevel::CAUTION, "should be CAUTION");

    // Rises to 2230 -- above raw 2200 threshold but within the 50-unit
    // hysteresis band (exit boundary is 2200 + 50 = 2250). Should NOT clear.
    auto e3 = detector.update({2.0, "HYD_SYS_PRESS", 2230.0});
    check(!e3.has_value(), "recovery within hysteresis band must not clear the alert");

    // 2260 is past the 2250 CAUTION exit boundary, so it de-escalates --
    // but 2260 is still below the 2500 low_advisory threshold, so it
    // lands at ADVISORY rather than clearing all the way to NONE.
    auto e4 = detector.update({3.0, "HYD_SYS_PRESS", 2260.0});
    check(e4.has_value(), "recovery past hysteresis boundary should de-escalate");
    if (e4) checkEqual(e4->new_level, AlertLevel::ADVISORY, "should de-escalate to ADVISORY, not skip past it");

    // Now clear fully.
    auto e5 = detector.update({4.0, "HYD_SYS_PRESS", 3000.0});
    check(e5.has_value(), "expected a clear event above all thresholds");
    if (e5) checkEqual(e5->new_level, AlertLevel::NONE, "should clear to NONE");
}

// REQ-THR-006: AlertManager arbitrates a single master level as the
// highest-priority level across all registered sensors, and updates
// it correctly as individual sensors escalate/clear independently.
void test_req_thr_006_master_priority_arbitration() {
    TEST("REQ-THR-006 master alert level is the max across all sensors");
    AlertManager manager;
    manager.registerSensor(makeHighSideConfig());
    manager.registerSensor(makeLowSideConfig());

    checkEqual(manager.masterLevel(), AlertLevel::NONE, "master should start at NONE");

    manager.processSample({0.0, "ENG1_OIL_TEMP", 112.0});  // ADVISORY
    checkEqual(manager.masterLevel(), AlertLevel::ADVISORY, "master should follow the single active ADVISORY");

    manager.processSample({1.0, "HYD_SYS_PRESS", 1700.0});  // WARNING (low side)
    checkEqual(manager.masterLevel(), AlertLevel::WARNING, "master should escalate to WARNING from the 2nd sensor");

    // First sensor clearing shouldn't drop master below the still-active
    // WARNING on the second sensor.
    manager.processSample({2.0, "ENG1_OIL_TEMP", 50.0});
    checkEqual(manager.masterLevel(), AlertLevel::WARNING, "master should stay WARNING while sensor 2 is still alerting");

    // Second sensor clears -> master drops to NONE.
    manager.processSample({3.0, "HYD_SYS_PRESS", 3000.0});
    checkEqual(manager.masterLevel(), AlertLevel::NONE, "master should return to NONE once all sensors clear");
}

// REQ-THR-007: Sensors are tracked independently -- samples for one
// sensor never affect another sensor's alert state.
void test_req_thr_007_independent_sensor_tracking() {
    TEST("REQ-THR-007 sensors are tracked independently of one another");
    AlertManager manager;
    manager.registerSensor(makeHighSideConfig());
    manager.registerSensor(makeLowSideConfig());

    manager.processSample({0.0, "ENG1_OIL_TEMP", 150.0});  // WARNING
    auto active = manager.activeAlerts();
    check(active.size() == 1, "expected exactly one active alert");
    if (active.size() == 1) {
        checkEqual(active[0].sensor_id, std::string("ENG1_OIL_TEMP"), "the active alert should be the oil temp sensor");
        checkEqual(active[0].level, AlertLevel::WARNING, "should be WARNING");
    }
}

// REQ-THR-008: Samples for an unregistered sensor_id are safely ignored
// (no crash, no event), since real embedded streams may include sensors
// this particular build's config doesn't cover.
void test_req_thr_008_unknown_sensor_ignored() {
    TEST("REQ-THR-008 unregistered sensor_id is ignored safely");
    AlertManager manager;
    manager.registerSensor(makeHighSideConfig());

    auto event = manager.processSample({0.0, "UNKNOWN_SENSOR", 999.0});
    check(!event.has_value(), "unregistered sensor should never produce an event");
    checkEqual(manager.masterLevel(), AlertLevel::NONE, "master level should be unaffected");
}

}  // namespace

int main() {
    test_req_thr_001_high_side_crossing_detected_immediately();
    test_req_thr_002_multi_level_escalation_in_one_sample();
    test_req_thr_003_hysteresis_prevents_chatter();
    test_req_thr_004_clear_and_recrossing();
    test_req_thr_005_low_side_thresholds_and_hysteresis();
    test_req_thr_006_master_priority_arbitration();
    test_req_thr_007_independent_sensor_tracking();
    test_req_thr_008_unknown_sensor_ignored();

    if (g_failures == 0) {
        std::cerr << "\nAll tests passed.\n";
        return 0;
    }
    std::cerr << "\n" << g_failures << " check(s) failed.\n";
    return 1;
}
