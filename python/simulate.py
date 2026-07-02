"""
simulate.py
Synthetic sensor-stream simulation harness for the C++ threshold/alerting
engine. Generates deterministic (seeded), repeatable time-series data for
common crew-alerting test patterns -- linear ramps, spikes, step changes,
and noisy dwell-at-threshold sequences -- and can drive the compiled
`sensor_monitor` binary against them.

This module is intentionally free of any test-framework dependency so it
can also be used interactively / from notebooks; pytest test cases in
tests/python/test_threshold_crossing.py import from here.
"""
from __future__ import annotations

import csv
import io
import random
import subprocess
from dataclasses import dataclass, field
from pathlib import Path
from typing import Iterable, List, Sequence, Tuple

REPO_ROOT = Path(__file__).resolve().parent.parent
DEFAULT_BINARY = REPO_ROOT / "build" / "sensor_monitor"
DEFAULT_CONFIG = REPO_ROOT / "configs" / "thresholds.csv"


@dataclass
class Sample:
    timestamp: float
    sensor_id: str
    value: float


@dataclass
class AlertEventRecord:
    kind: str  # "EVENT" or "MASTER"
    timestamp: float
    sensor_id: str = ""
    previous_level: str = ""
    new_level: str = ""
    value: float = 0.0
    message: str = ""


# --------------------------------------------------------------------------
# Synthetic stream generators
# --------------------------------------------------------------------------

def linear_ramp(sensor_id: str, start: float, end: float, n_samples: int,
                 dt: float = 1.0, t0: float = 0.0) -> List[Sample]:
    """A straight-line ramp from `start` to `end` over `n_samples` samples.
    Useful for verifying a single, clean threshold crossing (REQ-THR-001)."""
    if n_samples < 2:
        raise ValueError("n_samples must be >= 2")
    step = (end - start) / (n_samples - 1)
    return [
        Sample(timestamp=t0 + i * dt, sensor_id=sensor_id, value=start + i * step)
        for i in range(n_samples)
    ]


def step_change(sensor_id: str, before: float, after: float, n_before: int,
                 n_after: int, dt: float = 1.0, t0: float = 0.0) -> List[Sample]:
    """A flat run at `before`, then an instantaneous step to `after`.
    Useful for verifying multi-level escalation in a single sample
    (REQ-THR-002)."""
    samples = [
        Sample(timestamp=t0 + i * dt, sensor_id=sensor_id, value=before)
        for i in range(n_before)
    ]
    samples += [
        Sample(timestamp=t0 + (n_before + i) * dt, sensor_id=sensor_id, value=after)
        for i in range(n_after)
    ]
    return samples


def dwell_with_noise(sensor_id: str, center: float, noise_amplitude: float,
                      n_samples: int, seed: int, dt: float = 1.0,
                      t0: float = 0.0) -> List[Sample]:
    """Noisy dwell right around `center` +/- `noise_amplitude`. Used to
    verify hysteresis prevents chatter (REQ-THR-003) when a value hovers
    near a threshold. Seeded for repeatability."""
    rng = random.Random(seed)
    return [
        Sample(
            timestamp=t0 + i * dt,
            sensor_id=sensor_id,
            value=center + rng.uniform(-noise_amplitude, noise_amplitude),
        )
        for i in range(n_samples)
    ]


def spike(sensor_id: str, baseline: float, spike_value: float, n_baseline: int,
          spike_duration: int, dt: float = 1.0, t0: float = 0.0) -> List[Sample]:
    """Baseline, then a brief spike, then back to baseline. Verifies both
    an ENTER and a subsequent CLEAR event (REQ-THR-004)."""
    samples = [
        Sample(timestamp=t0 + i * dt, sensor_id=sensor_id, value=baseline)
        for i in range(n_baseline)
    ]
    offset = n_baseline
    samples += [
        Sample(timestamp=t0 + (offset + i) * dt, sensor_id=sensor_id, value=spike_value)
        for i in range(spike_duration)
    ]
    offset += spike_duration
    samples += [
        Sample(timestamp=t0 + (offset + i) * dt, sensor_id=sensor_id, value=baseline)
        for i in range(n_baseline)
    ]
    return samples


def merge_streams(*streams: Sequence[Sample]) -> List[Sample]:
    """Interleave multiple per-sensor streams into one timestamp-sorted
    stream, as a real multi-sensor data bus would deliver them. Ties are
    broken by input stream order for determinism."""
    all_samples: List[Tuple[int, Sample]] = []
    for idx, stream in enumerate(streams):
        all_samples.extend((idx, s) for s in stream)
    all_samples.sort(key=lambda pair: (pair[1].timestamp, pair[0]))
    return [s for _, s in all_samples]


# --------------------------------------------------------------------------
# Driving the compiled C++ binary
# --------------------------------------------------------------------------

def samples_to_csv(samples: Iterable[Sample]) -> str:
    buf = io.StringIO()
    writer = csv.writer(buf)
    writer.writerow(["timestamp", "sensor_id", "value"])
    for s in samples:
        writer.writerow([s.timestamp, s.sensor_id, s.value])
    return buf.getvalue()


def parse_alert_output(output: str) -> List[AlertEventRecord]:
    records: List[AlertEventRecord] = []
    for line in output.splitlines():
        if not line.strip():
            continue
        fields = line.split(",")
        kind = fields[0]
        if kind == "EVENT":
            _, ts, sensor_id, prev, new, value, *msg = fields
            records.append(AlertEventRecord(
                kind="EVENT", timestamp=float(ts), sensor_id=sensor_id,
                previous_level=prev, new_level=new, value=float(value),
                message=",".join(msg),
            ))
        elif kind == "MASTER":
            _, ts, prev, new = fields
            records.append(AlertEventRecord(
                kind="MASTER", timestamp=float(ts), previous_level=prev, new_level=new,
            ))
    return records


def run_binary(samples: Sequence[Sample], config_path: Path = DEFAULT_CONFIG,
                binary_path: Path = DEFAULT_BINARY) -> List[AlertEventRecord]:
    """Feed a synthetic sample stream into the compiled sensor_monitor
    binary and parse its alert-event output."""
    if not binary_path.exists():
        raise FileNotFoundError(
            f"sensor_monitor binary not found at {binary_path}. "
            "Build it first: cmake -S . -B build && cmake --build build"
        )
    input_csv = samples_to_csv(samples)
    result = subprocess.run(
        [str(binary_path), str(config_path)],
        input=input_csv,
        capture_output=True,
        text=True,
        check=True,
    )
    return parse_alert_output(result.stdout)


def events_for_sensor(records: Sequence[AlertEventRecord], sensor_id: str) -> List[AlertEventRecord]:
    return [r for r in records if r.kind == "EVENT" and r.sensor_id == sensor_id]


def master_events(records: Sequence[AlertEventRecord]) -> List[AlertEventRecord]:
    return [r for r in records if r.kind == "MASTER"]
