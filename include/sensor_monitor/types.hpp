// types.hpp
// Core data types for the embedded sensor monitoring & alerting system.
//
// Design note: alert severities are modeled after EICAS-style crew-alerting
// annunciation tiers (WARNING > CAUTION > ADVISORY), where WARNING demands
// immediate crew action, CAUTION requires awareness/near-term action, and
// ADVISORY is informational. NONE means the parameter is within normal range.
#pragma once

#include <cstdint>
#include <optional>
#include <string>

namespace sensor_monitor {

// Severity is ordered so that comparisons (>, <, >=) reflect priority.
// Higher integer value == higher priority == takes precedence when
// arbitrating which alert should be annunciated to the crew.
enum class AlertLevel : int {
    NONE = 0,
    ADVISORY = 1,
    CAUTION = 2,
    WARNING = 3
};

std::string toString(AlertLevel level);

// A single time-stamped reading from one sensor.
struct SensorSample {
    double timestamp = 0.0;      // seconds, monotonic
    std::string sensor_id;
    double value = 0.0;
};

// Threshold configuration for one sensor. Any bound left unset (nullopt)
// is simply not evaluated. A sensor may define a "high side" set
// (value rising is bad, e.g. oil temperature) and/or a "low side" set
// (value falling is bad, e.g. hydraulic pressure) simultaneously.
//
// hysteresis defines the deadband applied when *leaving* an alert level,
// to prevent chatter (rapid enter/clear oscillation) when a value hovers
// near a threshold. It is subtracted from high-side thresholds and added
// to low-side thresholds when computing the "clear" boundary.
struct ThresholdConfig {
    std::string sensor_id;
    std::string description;

    std::optional<double> high_warning;
    std::optional<double> high_caution;
    std::optional<double> high_advisory;

    std::optional<double> low_advisory;
    std::optional<double> low_caution;
    std::optional<double> low_warning;

    double hysteresis = 0.0;
};

// Emitted whenever a sensor's alert level changes (up OR down).
struct AlertEvent {
    double timestamp = 0.0;
    std::string sensor_id;
    AlertLevel previous_level = AlertLevel::NONE;
    AlertLevel new_level = AlertLevel::NONE;
    double value = 0.0;
    std::string message;

    bool isEscalation() const { return new_level > previous_level; }
};

}  // namespace sensor_monitor
