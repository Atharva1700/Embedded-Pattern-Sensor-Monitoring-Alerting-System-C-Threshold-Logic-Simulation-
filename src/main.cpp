// main.cpp
// CLI entry point for the sensor monitoring & alerting system.
//
// Usage:
//   sensor_monitor <threshold_config.csv> < sensor_stream.csv
//
// sensor_stream.csv (stdin) header: timestamp,sensor_id,value
// Output (stdout) is a CSV event log:
//   EVENT,timestamp,sensor_id,previous_level,new_level,value,message
//   MASTER,timestamp,previous_master_level,new_master_level
//
// This binary is intentionally a thin, deterministic driver so that the
// Python simulation harness can feed it synthetic streams and diff its
// output against expected requirement-mapped results.
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "sensor_monitor/alert_manager.hpp"
#include "sensor_monitor/config_loader.hpp"
#include "sensor_monitor/types.hpp"

namespace {

std::vector<std::string> splitCsvLine(const std::string& line) {
    std::vector<std::string> fields;
    std::stringstream ss(line);
    std::string field;
    while (std::getline(ss, field, ',')) {
        fields.push_back(field);
    }
    if (!line.empty() && line.back() == ',') {
        fields.push_back("");
    }
    return fields;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << "Usage: " << argv[0] << " <threshold_config.csv> < sensor_stream.csv\n";
        return 2;
    }

    using namespace sensor_monitor;

    AlertManager manager;
    try {
        auto configs = loadThresholdConfigFile(argv[1]);
        if (configs.empty()) {
            std::cerr << "Error: threshold config contained no sensors.\n";
            return 2;
        }
        for (const auto& cfg : configs) {
            manager.registerSensor(cfg);
        }
    } catch (const ConfigLoadError& e) {
        std::cerr << "Config error: " << e.what() << "\n";
        return 2;
    }

    std::string line;
    bool header_seen = false;
    AlertLevel previous_master = AlertLevel::NONE;
    long line_no = 0;

    while (std::getline(std::cin, line)) {
        ++line_no;
        if (line.empty()) continue;
        if (!header_seen) {
            header_seen = true;
            continue;  // skip "timestamp,sensor_id,value" header
        }

        const auto fields = splitCsvLine(line);
        if (fields.size() < 3) {
            std::cerr << "Warning: skipping malformed line " << line_no << ": " << line << "\n";
            continue;
        }

        SensorSample sample;
        try {
            sample.timestamp = std::stod(fields[0]);
            sample.sensor_id = fields[1];
            sample.value = std::stod(fields[2]);
        } catch (const std::exception&) {
            std::cerr << "Warning: skipping unparsable line " << line_no << ": " << line << "\n";
            continue;
        }

        auto event = manager.processSample(sample);
        if (event) {
            std::cout << "EVENT," << event->timestamp << "," << event->sensor_id << ","
                       << toString(event->previous_level) << "," << toString(event->new_level) << ","
                       << event->value << "," << event->message << "\n";
        }

        AlertLevel current_master = manager.masterLevel();
        if (current_master != previous_master) {
            std::cout << "MASTER," << sample.timestamp << "," << toString(previous_master) << ","
                       << toString(current_master) << "\n";
            previous_master = current_master;
        }
    }

    return 0;
}
