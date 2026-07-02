#include "sensor_monitor/alert_manager.hpp"

#include <algorithm>

namespace sensor_monitor {

void AlertManager::registerSensor(const ThresholdConfig& config) {
    detectors_.emplace(config.sensor_id, ThresholdDetector(config));
}

std::optional<AlertEvent> AlertManager::processSample(const SensorSample& sample) {
    auto it = detectors_.find(sample.sensor_id);
    if (it == detectors_.end()) {
        return std::nullopt;
    }
    return it->second.update(sample);
}

AlertLevel AlertManager::masterLevel() const {
    AlertLevel highest = AlertLevel::NONE;
    for (const auto& [id, detector] : detectors_) {
        if (detector.currentLevel() > highest) {
            highest = detector.currentLevel();
        }
    }
    return highest;
}

std::vector<ActiveAlert> AlertManager::activeAlerts() const {
    std::vector<ActiveAlert> result;
    for (const auto& [id, detector] : detectors_) {
        if (detector.currentLevel() > AlertLevel::NONE) {
            result.push_back(ActiveAlert{id, detector.currentLevel(), detector.config().description});
        }
    }
    std::sort(result.begin(), result.end(), [](const ActiveAlert& a, const ActiveAlert& b) {
        if (a.level != b.level) return a.level > b.level;  // highest severity first
        return a.sensor_id < b.sensor_id;                  // deterministic tiebreak
    });
    return result;
}

}  // namespace sensor_monitor
