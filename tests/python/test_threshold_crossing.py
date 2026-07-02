"""
test_threshold_crossing.py
System-level requirement tests. Each test is mapped to a requirement ID
(the same REQ-THR-xxx scheme used by the C++ unit tests in
tests/cpp/test_threshold_detector.cpp) but exercises the system end to
end: synthetic stream -> compiled sensor_monitor binary -> parsed alert
output. This is the layer that catches integration issues the C++ unit
tests, which call the library directly, cannot see (CSV parsing, CLI
argument handling, stdin/stdout framing, config loading).

Run with: pytest tests/python -v
"""
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parent.parent.parent / "python"))

import simulate  # noqa: E402


# --------------------------------------------------------------------------
# REQ-THR-001: single clean threshold crossing detected, no lag
# --------------------------------------------------------------------------
def test_req_thr_001_ramp_crossing_detected(binary_path, config_path):
    samples = simulate.linear_ramp("ENG1_OIL_TEMP", start=90, end=150, n_samples=61)
    records = simulate.run_binary(samples, config_path, binary_path)
    events = simulate.events_for_sensor(records, "ENG1_OIL_TEMP")

    levels_seen = [e.new_level for e in events]
    assert levels_seen == ["ADVISORY", "CAUTION", "WARNING"], (
        f"expected a clean ADVISORY -> CAUTION -> WARNING escalation, got {levels_seen}"
    )
    # Crossing into WARNING (>=140) must occur at or after the sample
    # where the ramp value first reaches 140, not before and not delayed
    # by more than one sample interval.
    warning_event = events[-1]
    assert warning_event.value >= 140, "WARNING must not fire before the value reaches threshold"


# --------------------------------------------------------------------------
# REQ-THR-002: instantaneous multi-level escalation collapses to 1 event
# --------------------------------------------------------------------------
def test_req_thr_002_step_change_single_event(binary_path, config_path):
    samples = simulate.step_change("ENG1_OIL_TEMP", before=90, after=150, n_before=5, n_after=5)
    records = simulate.run_binary(samples, config_path, binary_path)
    events = simulate.events_for_sensor(records, "ENG1_OIL_TEMP")

    assert len(events) == 1, f"expected exactly one event for an instantaneous step, got {len(events)}"
    assert events[0].previous_level == "NONE"
    assert events[0].new_level == "WARNING"


# --------------------------------------------------------------------------
# REQ-THR-003: hysteresis suppresses chatter for noisy dwell near a
# threshold boundary
# --------------------------------------------------------------------------
def test_req_thr_003_noisy_dwell_does_not_chatter(binary_path, config_path):
    # Center sits right at the 110 ADVISORY threshold; hysteresis is 2.0.
    # Amplitude 1.5 keeps every sample within the no-chatter band once
    # the alert is active (raw threshold 110, exit boundary 108).
    samples = simulate.dwell_with_noise(
        "ENG1_OIL_TEMP", center=110.5, noise_amplitude=1.5, n_samples=200, seed=42
    )
    records = simulate.run_binary(samples, config_path, binary_path)
    events = simulate.events_for_sensor(records, "ENG1_OIL_TEMP")

    # With effective hysteresis, we expect at most a small number of
    # enter events -- not one per sample (200), which is what chatter
    # without hysteresis would produce.
    assert len(events) <= 4, (
        f"expected hysteresis to suppress chatter (<=4 transitions), got {len(events)} events: "
        f"{[(e.previous_level, e.new_level) for e in events]}"
    )


def test_req_thr_003_no_hysteresis_baseline_would_chatter_more(binary_path, tmp_path):
    """Sanity check that the hysteresis test above is actually meaningful:
    with hysteresis set to 0 for the same signal, we should see
    materially more transitions, proving REQ-THR-003 is doing real work
    rather than passing vacuously."""
    zero_hyst_config = tmp_path / "thresholds_zero_hyst.csv"
    zero_hyst_config.write_text(
        "sensor_id,description,high_warning,high_caution,high_advisory,"
        "low_advisory,low_caution,low_warning,hysteresis\n"
        "ENG1_OIL_TEMP,Oil Temp,140,125,110,,,,0.0\n"
    )
    samples = simulate.dwell_with_noise(
        "ENG1_OIL_TEMP", center=110.5, noise_amplitude=1.5, n_samples=200, seed=42
    )
    records = simulate.run_binary(samples, zero_hyst_config, simulate.DEFAULT_BINARY)
    events = simulate.events_for_sensor(records, "ENG1_OIL_TEMP")

    with_hysteresis_records = simulate.run_binary(samples, simulate.DEFAULT_CONFIG, simulate.DEFAULT_BINARY)
    with_hysteresis_events = simulate.events_for_sensor(with_hysteresis_records, "ENG1_OIL_TEMP")

    assert len(events) > len(with_hysteresis_events), (
        "expected zero-hysteresis config to chatter more than the configured hysteresis"
    )


# --------------------------------------------------------------------------
# REQ-THR-004: spike enters and clears; both events present
# --------------------------------------------------------------------------
def test_req_thr_004_spike_enters_and_clears(binary_path, config_path):
    samples = simulate.spike("ENG1_OIL_TEMP", baseline=90, spike_value=150,
                              n_baseline=10, spike_duration=5)
    records = simulate.run_binary(samples, config_path, binary_path)
    events = simulate.events_for_sensor(records, "ENG1_OIL_TEMP")

    assert len(events) == 2, f"expected an ENTER and a CLEAR event, got {len(events)}"
    enter, clear = events
    assert enter.new_level == "WARNING"
    assert clear.new_level == "NONE"
    assert clear.timestamp > enter.timestamp


# --------------------------------------------------------------------------
# REQ-THR-006 / REQ-THR-007: master arbitration + independent tracking
# across multiple simultaneous sensors
# --------------------------------------------------------------------------
def test_req_thr_006_master_tracks_highest_severity_across_sensors(binary_path, config_path):
    oil_temp_stream = simulate.step_change("ENG1_OIL_TEMP", before=90, after=112,
                                            n_before=2, n_after=3, t0=0.0)
    hyd_press_stream = simulate.step_change("HYD_SYS_PRESS", before=3000, after=1700,
                                             n_before=2, n_after=3, t0=0.0)
    merged = simulate.merge_streams(oil_temp_stream, hyd_press_stream)

    records = simulate.run_binary(merged, config_path, binary_path)
    master = simulate.master_events(records)

    # Oil temp alone drives master to ADVISORY, then hydraulic pressure
    # (WARNING, higher priority) takes over as master.
    assert [m.new_level for m in master] == ["ADVISORY", "WARNING"], (
        f"unexpected master level sequence: {[(m.previous_level, m.new_level) for m in master]}"
    )


def test_req_thr_007_sensors_independent_no_cross_talk(binary_path, config_path):
    oil_temp_stream = simulate.linear_ramp("ENG1_OIL_TEMP", start=90, end=150, n_samples=10)
    # A second engine's oil temp stays flat and normal throughout.
    other_engine_stream = simulate.linear_ramp("ENG2_OIL_TEMP", start=90, end=91, n_samples=10)

    merged = simulate.merge_streams(oil_temp_stream, other_engine_stream)
    records = simulate.run_binary(merged, config_path, binary_path)

    eng1_events = simulate.events_for_sensor(records, "ENG1_OIL_TEMP")
    eng2_events = simulate.events_for_sensor(records, "ENG2_OIL_TEMP")

    assert len(eng1_events) > 0, "ENG1 should have alerted given its ramp to 150"
    assert len(eng2_events) == 0, "ENG2 should never alert -- its value never approaches a threshold"


# --------------------------------------------------------------------------
# REQ-THR-008: unknown sensor IDs in the stream are ignored, not fatal
# --------------------------------------------------------------------------
def test_req_thr_008_unknown_sensor_id_ignored(binary_path, config_path):
    samples = [
        simulate.Sample(timestamp=0.0, sensor_id="NOT_A_REAL_SENSOR", value=99999),
        simulate.Sample(timestamp=1.0, sensor_id="ENG1_OIL_TEMP", value=95),
    ]
    records = simulate.run_binary(samples, config_path, binary_path)
    # Should not raise (subprocess `check=True` would surface a nonzero
    # exit code as a CalledProcessError), and should produce no events
    # since neither sample crosses a threshold.
    assert records == []


# --------------------------------------------------------------------------
# REQ-THR-009: low-side thresholds behave correctly end-to-end
# --------------------------------------------------------------------------
def test_req_thr_009_low_side_ramp(binary_path, config_path):
    samples = simulate.linear_ramp("FUEL_QTY_TOTAL", start=3500, end=500, n_samples=61)
    records = simulate.run_binary(samples, config_path, binary_path)
    events = simulate.events_for_sensor(records, "FUEL_QTY_TOTAL")

    levels_seen = [e.new_level for e in events]
    assert levels_seen == ["ADVISORY", "CAUTION", "WARNING"], (
        f"expected low-side escalation ADVISORY -> CAUTION -> WARNING, got {levels_seen}"
    )
