#include "sensor_monitor/threshold_detector.hpp"

#include <algorithm>

namespace sensor_monitor {

ThresholdDetector::ThresholdDetector(ThresholdConfig config)
    : config_(std::move(config)) {}

AlertLevel ThresholdDetector::rawLevel(double value) const {
    // High side: value rising past a threshold is unsafe.
    if (config_.high_warning && value >= *config_.high_warning) return AlertLevel::WARNING;
    if (config_.high_caution && value >= *config_.high_caution) return AlertLevel::CAUTION;
    if (config_.high_advisory && value >= *config_.high_advisory) return AlertLevel::ADVISORY;

    // Low side: value falling past a threshold is unsafe.
    if (config_.low_warning && value <= *config_.low_warning) return AlertLevel::WARNING;
    if (config_.low_caution && value <= *config_.low_caution) return AlertLevel::CAUTION;
    if (config_.low_advisory && value <= *config_.low_advisory) return AlertLevel::ADVISORY;

    return AlertLevel::NONE;
}

ThresholdDetector::Direction ThresholdDetector::rawDirection(double value) const {
    if (config_.high_warning && value >= *config_.high_warning) return Direction::HIGH;
    if (config_.high_caution && value >= *config_.high_caution) return Direction::HIGH;
    if (config_.high_advisory && value >= *config_.high_advisory) return Direction::HIGH;

    if (config_.low_warning && value <= *config_.low_warning) return Direction::LOW;
    if (config_.low_caution && value <= *config_.low_caution) return Direction::LOW;
    if (config_.low_advisory && value <= *config_.low_advisory) return Direction::LOW;

    return Direction::NONE;
}

std::optional<double> ThresholdDetector::exitThreshold(AlertLevel level, Direction dir) const {
    if (dir == Direction::HIGH) {
        switch (level) {
            case AlertLevel::WARNING:
                return config_.high_warning ? std::optional<double>(*config_.high_warning - config_.hysteresis)
                                             : std::nullopt;
            case AlertLevel::CAUTION:
                return config_.high_caution ? std::optional<double>(*config_.high_caution - config_.hysteresis)
                                             : std::nullopt;
            case AlertLevel::ADVISORY:
                return config_.high_advisory ? std::optional<double>(*config_.high_advisory - config_.hysteresis)
                                              : std::nullopt;
            default:
                return std::nullopt;
        }
    }
    if (dir == Direction::LOW) {
        switch (level) {
            case AlertLevel::WARNING:
                return config_.low_warning ? std::optional<double>(*config_.low_warning + config_.hysteresis)
                                            : std::nullopt;
            case AlertLevel::CAUTION:
                return config_.low_caution ? std::optional<double>(*config_.low_caution + config_.hysteresis)
                                            : std::nullopt;
            case AlertLevel::ADVISORY:
                return config_.low_advisory ? std::optional<double>(*config_.low_advisory + config_.hysteresis)
                                             : std::nullopt;
            default:
                return std::nullopt;
        }
    }
    return std::nullopt;
}

bool ThresholdDetector::hasCleared(double value, AlertLevel level, Direction dir) const {
    auto threshold = exitThreshold(level, dir);
    if (!threshold) return true;  // Not configured -> nothing to hold it back.
    if (dir == Direction::HIGH) return value < *threshold;
    if (dir == Direction::LOW) return value > *threshold;
    return true;
}

std::optional<AlertEvent> ThresholdDetector::update(const SensorSample& sample) {
    const double value = sample.value;
    const AlertLevel raw = rawLevel(value);
    const Direction raw_dir = rawDirection(value);

    AlertLevel new_level = current_level_;
    Direction new_direction = current_direction_;

    if (raw >= current_level_) {
        // Escalating (or steady at the same/higher level): no hysteresis
        // needed to *enter* or *stay in* an alert -- the raw threshold
        // crossing is authoritative and immediate.
        new_level = raw;
        new_direction = (raw == AlertLevel::NONE) ? Direction::NONE : raw_dir;
    } else {
        // Candidate wants to de-escalate. Only allow it if the value has
        // cleared the hysteresis-adjusted exit boundary of the level we
        // are currently in. This prevents rapid enter/clear chatter when
        // a noisy signal sits right at a threshold.
        if (hasCleared(value, current_level_, current_direction_)) {
            new_level = raw;
            new_direction = (raw == AlertLevel::NONE) ? Direction::NONE : raw_dir;
        }
        // else: stay at current_level_ / current_direction_ (no change).
    }

    if (new_level == current_level_) {
        return std::nullopt;
    }

    AlertEvent event;
    event.timestamp = sample.timestamp;
    event.sensor_id = config_.sensor_id;
    event.previous_level = current_level_;
    event.new_level = new_level;
    event.value = value;
    event.message = config_.description.empty() ? config_.sensor_id : config_.description;

    current_level_ = new_level;
    current_direction_ = new_direction;

    return event;
}

}  // namespace sensor_monitor
