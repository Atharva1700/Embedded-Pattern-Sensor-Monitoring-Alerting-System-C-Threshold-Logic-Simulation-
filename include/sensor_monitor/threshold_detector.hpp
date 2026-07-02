// threshold_detector.hpp
// Per-sensor deterministic threshold-crossing detection with hysteresis.
#pragma once

#include <optional>
#include <vector>

#include "sensor_monitor/types.hpp"

namespace sensor_monitor {

// Tracks the current alert state for a single sensor and produces
// AlertEvents whenever the state changes as new samples arrive.
//
// The detector is deterministic and stateless with respect to time other
// than "current level": feeding the same sample sequence always produces
// the same event sequence, which is what makes it possible to write
// repeatable, requirement-mapped test cases against it.
class ThresholdDetector {
public:
    explicit ThresholdDetector(ThresholdConfig config);

    // Feed one new sample. Returns an AlertEvent if the alert level
    // changed as a result of this sample; otherwise returns std::nullopt.
    std::optional<AlertEvent> update(const SensorSample& sample);

    AlertLevel currentLevel() const { return current_level_; }
    const ThresholdConfig& config() const { return config_; }

private:
    enum class Direction { NONE, HIGH, LOW };

    // Raw level implied by value alone, ignoring hysteresis entirely.
    AlertLevel rawLevel(double value) const;

    // Which side (HIGH/LOW) produced the raw level for this value, if any.
    Direction rawDirection(double value) const;

    // The threshold that must be recrossed (with hysteresis applied) to
    // leave `level` in direction `dir`. Returns nullopt if `level`/`dir`
    // combination isn't configured (shouldn't happen in practice).
    std::optional<double> exitThreshold(AlertLevel level, Direction dir) const;

    // True if `value` has cleared past the exit threshold for `level`/`dir`,
    // i.e. it is safe to drop below `level`.
    bool hasCleared(double value, AlertLevel level, Direction dir) const;

    ThresholdConfig config_;
    AlertLevel current_level_ = AlertLevel::NONE;
    Direction current_direction_ = Direction::NONE;
};

}  // namespace sensor_monitor
