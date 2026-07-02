# Embedded-Pattern Sensor Monitoring & Alerting System

A small, dependency-free C++ engine for deterministic threshold-crossing
detection and priority-based alert classification on time-series sensor
data, paired with a Python simulation harness for generating synthetic
sensor streams and running repeatable, requirement-mapped tests against
the compiled binary.

The design studies crew-alerting-style logic — the kind of pattern behind
EICAS/ECAM-style cockpit annunciation — without claiming to be flight
software: independent per-parameter threshold monitoring, WARNING /
CAUTION / ADVISORY severity tiers, hysteresis to suppress alert chatter,
and priority arbitration of many parameter alerts into a single master
alert state.

## Why it's built this way

- **Deterministic, stateless-per-sample core.** `ThresholdDetector`
  depends only on its configured thresholds and its current level —
  feeding the same sample sequence always produces the same event
  sequence. That determinism is what makes requirement-mapped test
  cases meaningful rather than incidental.
- **Hysteresis on exit, not entry.** Escalating into a higher alert
  level is always immediate (safety-critical systems should never
  delay telling you something is wrong). De-escalating requires the
  value to clear a hysteresis-adjusted boundary, so a noisy signal
  sitting right at a threshold doesn't chatter the alert on and off.
- **No JSON/XML dependency.** Threshold configuration is a small CSV
  format, parsed by hand. This keeps the CMake build free of external
  library dependencies, closer to what an embedded/RTOS target would
  tolerate, and easy to review line-by-line.
- **Two test layers, on purpose.** C++ unit tests
  (`tests/cpp/test_threshold_detector.cpp`) exercise the library
  directly and catch logic bugs. Python system tests
  (`tests/python/test_threshold_crossing.py`) drive the *compiled CLI
  binary* through stdin/stdout, catching integration issues (CSV
  framing, config loading, process exit codes) the unit tests can't
  see. Both layers use the same REQ-THR-xxx requirement IDs so a
  failure is traceable back to what behavior broke.

## Architecture

```
include/sensor_monitor/
  types.hpp              AlertLevel, SensorSample, ThresholdConfig, AlertEvent
  threshold_detector.hpp Per-sensor crossing detection + hysteresis
  alert_manager.hpp       Multi-sensor aggregation + master-level arbitration
  config_loader.hpp       CSV threshold-config parsing

src/
  types.cpp
  threshold_detector.cpp
  alert_manager.cpp
  config_loader.cpp
  main.cpp                CLI: stdin sensor stream -> stdout alert events

tests/cpp/test_threshold_detector.cpp   Unit tests (no external framework)
tests/python/test_threshold_crossing.py System tests (pytest, drives the binary)
tests/python/conftest.py                Auto-builds the binary if missing

python/simulate.py        Synthetic stream generators + binary-driving harness
configs/thresholds.csv    Example multi-sensor threshold configuration
```

### Data flow

```
sensor_stream.csv (timestamp,sensor_id,value)
        │
        ▼
  AlertManager ──┬── ThresholdDetector (per sensor, independent state)
        │        └── ThresholdDetector
        │
        ├── per-sensor AlertEvent on any level change (EVENT lines)
        └── masterLevel() = max(all active sensor levels)  (MASTER lines)
```

## Alert severity model

| Level    | Meaning                                   |
|----------|--------------------------------------------|
| WARNING  | Immediate crew/operator action required    |
| CAUTION  | Awareness / near-term action required      |
| ADVISORY | Informational                              |
| NONE     | Parameter within normal range              |

Each sensor can define high-side thresholds (value rising is unsafe,
e.g. oil temperature), low-side thresholds (value falling is unsafe,
e.g. hydraulic pressure), or both, each with independent
WARNING/CAUTION/ADVISORY breakpoints and a single hysteresis value.

## Requirements traceability

| Requirement | Description                                                        | C++ test                                  | Python test                                    |
|-------------|---------------------------------------------------------------------|--------------------------------------------|--------------------------------------------------|
| REQ-THR-001 | High-side threshold crossing detected on the crossing sample, no lag | `test_req_thr_001_...`                    | `test_req_thr_001_ramp_crossing_detected`       |
| REQ-THR-002 | Multi-level escalation in a single sample collapses to one event    | `test_req_thr_002_...`                    | `test_req_thr_002_step_change_single_event`     |
| REQ-THR-003 | Hysteresis suppresses chatter near a threshold boundary              | `test_req_thr_003_...`                    | `test_req_thr_003_noisy_dwell_does_not_chatter` + baseline check |
| REQ-THR-004 | Clear event on recovery; fresh alert on re-crossing                  | `test_req_thr_004_...`                    | `test_req_thr_004_spike_enters_and_clears`      |
| REQ-THR-005 | Low-side thresholds behave symmetrically to high-side                | `test_req_thr_005_...`                    | `test_req_thr_009_low_side_ramp`                |
| REQ-THR-006 | Master alert level = highest-priority level across all sensors       | `test_req_thr_006_...`                    | `test_req_thr_006_master_tracks_highest_severity_across_sensors` |
| REQ-THR-007 | Sensors are tracked fully independently (no cross-talk)              | `test_req_thr_007_...`                    | `test_req_thr_007_sensors_independent_no_cross_talk` |
| REQ-THR-008 | Unregistered sensor IDs in the stream are ignored, not fatal          | `test_req_thr_008_...`                    | `test_req_thr_008_unknown_sensor_id_ignored`    |

## Build

Requires CMake >= 3.16 and a C++17 compiler. No external C++
dependencies.

```bash
cmake -S . -B build
cmake --build build -j4
```

This produces `build/sensor_monitor` (the CLI) and `build/unit_tests`.

## Run

```bash
./build/sensor_monitor configs/thresholds.csv < sensor_stream.csv
```

Input (`sensor_stream.csv`, on stdin) is `timestamp,sensor_id,value`
with a header row. Output (stdout) is:

```
EVENT,<timestamp>,<sensor_id>,<previous_level>,<new_level>,<value>,<message>
MASTER,<timestamp>,<previous_master_level>,<new_master_level>
```

## Test

```bash
# C++ unit tests
cd build && ctest --output-on-failure

# Python system tests (auto-builds the binary if it isn't already built)
pip install -r requirements.txt
pytest tests/python -v
```

## Example

```bash
$ printf "timestamp,sensor_id,value\n0.0,ENG1_OIL_TEMP,95\n1.0,ENG1_OIL_TEMP,112\n2.0,HYD_SYS_PRESS,1700\n" \
    | ./build/sensor_monitor configs/thresholds.csv
EVENT,1,ENG1_OIL_TEMP,NONE,ADVISORY,112,Engine 1 Oil Temperature (deg C)
MASTER,1,NONE,ADVISORY
EVENT,2,HYD_SYS_PRESS,NONE,WARNING,1700,Hydraulic System Pressure (psi)
MASTER,2,ADVISORY,WARNING
```

## Scope and disclaimers

This is a portfolio-style engineering exercise in alerting-logic design
patterns, not certified or flight-qualified software, and makes no
claim of conformance to any aviation standard (e.g. DO-178C) or to any
specific real-world crew-alerting system's actual threshold values or
behavior.
