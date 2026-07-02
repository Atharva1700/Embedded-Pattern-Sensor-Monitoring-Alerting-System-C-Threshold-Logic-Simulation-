// alert_manager.hpp
// Aggregates per-sensor ThresholdDetectors and arbitrates a single
// "master" alert level across all sensors, mirroring how a crew-alerting
// system (e.g. EICAS master CAUTION/WARNING annunciators) rolls many
// individual parameter alerts up into one top-level indication.
#pragma once

#include <map>
#include <string>
#include <vector>

#include "sensor_monitor/threshold_detector.hpp"
#include "sensor_monitor/types.hpp"

namespace sensor_monitor {

// One row of the manager's "what's currently active" view.
struct ActiveAlert {
    std::string sensor_id;
    AlertLevel level;
    std::string message;
};

class AlertManager {
public:
    // Registers a sensor and its threshold configuration. Must be called
    // once per sensor before samples for that sensor are processed.
    void registerSensor(const ThresholdConfig& config);

    // Feed one sample for whichever sensor it belongs to. Returns any
    // per-sensor AlertEvent produced (level change for that one sensor).
    // Unknown sensor_ids are ignored (returns nullopt) rather than
    // throwing, since a real embedded stream may include sensors this
    // build doesn't have thresholds configured for.
    std::optional<AlertEvent> processSample(const SensorSample& sample);

    // Highest-priority level currently active across all sensors.
    // This is the value that would drive a master CAUTION/WARNING light.
    AlertLevel masterLevel() const;

    // All sensors currently at or above ADVISORY, sorted highest severity
    // first (ties broken by sensor_id for determinism).
    std::vector<ActiveAlert> activeAlerts() const;

private:
    std::map<std::string, ThresholdDetector> detectors_;
};

}  // namespace sensor_monitor
