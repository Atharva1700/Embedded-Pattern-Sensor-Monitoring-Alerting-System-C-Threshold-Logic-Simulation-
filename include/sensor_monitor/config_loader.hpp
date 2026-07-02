// config_loader.hpp
// Loads sensor threshold configuration from a dependency-free CSV format,
// intentionally avoiding a JSON library dependency to keep the build
// portable for embedded-style toolchains.
//
// Expected header (order-independent, matched by name):
//   sensor_id,description,high_warning,high_caution,high_advisory,
//   low_advisory,low_caution,low_warning,hysteresis
// Any threshold cell may be left blank to mean "not configured".
#pragma once

#include <stdexcept>
#include <string>
#include <vector>

#include "sensor_monitor/types.hpp"

namespace sensor_monitor {

class ConfigLoadError : public std::runtime_error {
public:
    explicit ConfigLoadError(const std::string& what) : std::runtime_error(what) {}
};

// Parses threshold configs from an already-opened CSV stream's full text.
std::vector<ThresholdConfig> parseThresholdConfigCsv(const std::string& csv_text);

// Convenience wrapper: reads a file path and parses it.
std::vector<ThresholdConfig> loadThresholdConfigFile(const std::string& path);

}  // namespace sensor_monitor
