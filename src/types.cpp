#include "sensor_monitor/types.hpp"

namespace sensor_monitor {

std::string toString(AlertLevel level) {
    switch (level) {
        case AlertLevel::NONE: return "NONE";
        case AlertLevel::ADVISORY: return "ADVISORY";
        case AlertLevel::CAUTION: return "CAUTION";
        case AlertLevel::WARNING: return "WARNING";
    }
    return "UNKNOWN";
}

}  // namespace sensor_monitor
