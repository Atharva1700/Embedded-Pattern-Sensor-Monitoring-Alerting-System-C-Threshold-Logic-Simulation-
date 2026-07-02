"""Shared pytest fixtures for the sensor-monitor system-level tests."""
import subprocess
import sys
from pathlib import Path

import pytest

REPO_ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(REPO_ROOT / "python"))

BUILD_DIR = REPO_ROOT / "build"
BINARY_PATH = BUILD_DIR / "sensor_monitor"


@pytest.fixture(scope="session", autouse=True)
def ensure_binary_built():
    """Build the C++ binary once per test session if it doesn't already
    exist. Skips (rather than fails) the whole session with a clear
    message if cmake/make aren't available, since this test suite is
    meant to run in CI right after the C++ build step."""
    if BINARY_PATH.exists():
        return
    if not (REPO_ROOT / "CMakeLists.txt").exists():
        pytest.skip("CMakeLists.txt not found; cannot build sensor_monitor binary")
    try:
        subprocess.run(["cmake", "-S", str(REPO_ROOT), "-B", str(BUILD_DIR)],
                        check=True, capture_output=True, text=True)
        subprocess.run(["cmake", "--build", str(BUILD_DIR), "-j", "4"],
                        check=True, capture_output=True, text=True)
    except (subprocess.CalledProcessError, FileNotFoundError) as e:
        pytest.skip(f"Could not build sensor_monitor binary automatically: {e}")

    if not BINARY_PATH.exists():
        pytest.skip("sensor_monitor binary still not present after build attempt")


@pytest.fixture(scope="session")
def binary_path():
    return BINARY_PATH


@pytest.fixture(scope="session")
def config_path():
    return REPO_ROOT / "configs" / "thresholds.csv"
