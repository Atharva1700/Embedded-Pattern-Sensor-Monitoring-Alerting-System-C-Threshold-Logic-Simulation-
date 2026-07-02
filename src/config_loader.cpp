#include "sensor_monitor/config_loader.hpp"

#include <fstream>
#include <optional>
#include <sstream>
#include <unordered_map>

namespace sensor_monitor {

namespace {

std::string trim(const std::string& s) {
    const char* ws = " \t\r\n";
    const auto start = s.find_first_not_of(ws);
    if (start == std::string::npos) return "";
    const auto end = s.find_last_not_of(ws);
    return s.substr(start, end - start + 1);
}

std::vector<std::string> splitCsvLine(const std::string& line) {
    std::vector<std::string> fields;
    std::stringstream ss(line);
    std::string field;
    while (std::getline(ss, field, ',')) {
        fields.push_back(trim(field));
    }
    // getline drops a trailing empty field after a final comma; restore it.
    if (!line.empty() && line.back() == ',') {
        fields.push_back("");
    }
    return fields;
}

std::optional<double> parseOptionalDouble(const std::string& cell) {
    if (cell.empty()) return std::nullopt;
    try {
        return std::stod(cell);
    } catch (const std::exception&) {
        throw ConfigLoadError("Invalid numeric value in threshold config: '" + cell + "'");
    }
}

}  // namespace

std::vector<ThresholdConfig> parseThresholdConfigCsv(const std::string& csv_text) {
    std::vector<ThresholdConfig> configs;
    std::stringstream stream(csv_text);
    std::string line;

    if (!std::getline(stream, line)) {
        throw ConfigLoadError("Threshold config is empty (missing header row).");
    }
    const auto header = splitCsvLine(line);
    std::unordered_map<std::string, size_t> col;
    for (size_t i = 0; i < header.size(); ++i) {
        col[header[i]] = i;
    }

    const std::vector<std::string> required = {"sensor_id", "hysteresis"};
    for (const auto& name : required) {
        if (col.find(name) == col.end()) {
            throw ConfigLoadError("Threshold config header missing required column: " + name);
        }
    }

    auto getCell = [&](const std::vector<std::string>& fields, const std::string& name) -> std::string {
        auto it = col.find(name);
        if (it == col.end() || it->second >= fields.size()) return "";
        return fields[it->second];
    };

    size_t line_no = 1;
    while (std::getline(stream, line)) {
        ++line_no;
        if (trim(line).empty()) continue;

        const auto fields = splitCsvLine(line);
        ThresholdConfig cfg;
        cfg.sensor_id = getCell(fields, "sensor_id");
        if (cfg.sensor_id.empty()) {
            throw ConfigLoadError("Threshold config line " + std::to_string(line_no) + ": missing sensor_id");
        }
        cfg.description = getCell(fields, "description");
        cfg.high_warning = parseOptionalDouble(getCell(fields, "high_warning"));
        cfg.high_caution = parseOptionalDouble(getCell(fields, "high_caution"));
        cfg.high_advisory = parseOptionalDouble(getCell(fields, "high_advisory"));
        cfg.low_advisory = parseOptionalDouble(getCell(fields, "low_advisory"));
        cfg.low_caution = parseOptionalDouble(getCell(fields, "low_caution"));
        cfg.low_warning = parseOptionalDouble(getCell(fields, "low_warning"));

        const std::string hyst_cell = getCell(fields, "hysteresis");
        cfg.hysteresis = hyst_cell.empty() ? 0.0 : *parseOptionalDouble(hyst_cell);

        configs.push_back(std::move(cfg));
    }

    return configs;
}

std::vector<ThresholdConfig> loadThresholdConfigFile(const std::string& path) {
    std::ifstream file(path);
    if (!file.is_open()) {
        throw ConfigLoadError("Could not open threshold config file: " + path);
    }
    std::stringstream buffer;
    buffer << file.rdbuf();
    return parseThresholdConfigCsv(buffer.str());
}

}  // namespace sensor_monitor
