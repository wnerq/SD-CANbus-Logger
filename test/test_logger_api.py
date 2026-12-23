import os
import pytest
import requests

BASE_URL = os.getenv("LOGGER_BASE_URL", "http://192.168.4.1").rstrip("/")
TIMEOUT = float(os.getenv("LOGGER_TIMEOUT", "8"))
EXPECTED_FIRMWARE = os.getenv("LOGGER_EXPECTED_FIRMWARE", "V17").strip()

session = requests.Session()


def get_json(path, **kwargs):
    response = session.get(f"{BASE_URL}{path}", timeout=TIMEOUT, **kwargs)
    assert response.status_code == 200, (
        f"GET {path}: expected HTTP 200, got {response.status_code}: "
        f"{response.text[:500]}"
    )
    return response.json()


@pytest.fixture(scope="session")
def status():
    return get_json("/api/status")


def test_dashboard_served():
    response = session.get(f"{BASE_URL}/", timeout=TIMEOUT)
    assert response.status_code == 200
    assert "text/html" in response.headers.get("Content-Type", "").lower()
    assert len(response.content) > 100


def test_status_api_and_firmware(status):
    assert isinstance(status, dict)
    for key in ("firmware", "uptimeMs", "health", "heapFree"):
        assert key in status, f"/api/status missing expected field: {key}"
    assert isinstance(status["uptimeMs"], (int, float))
    assert status["uptimeMs"] >= 0
    assert isinstance(status["heapFree"], (int, float))
    assert status["heapFree"] >= 0

    if EXPECTED_FIRMWARE.lower() != "any":
        assert status["firmware"] == EXPECTED_FIRMWARE, (
            f"Expected firmware {EXPECTED_FIRMWARE}, got {status['firmware']}"
        )


def test_wifi_and_mdns_status_fields(status):
    # V17 reports initialization/configuration state. This test deliberately
    # does not claim that the PC can resolve the .local hostname.
    for key in (
        "wifiMode", "apIp", "staConfigured", "staConnected", "staIp",
        "mdnsStarted", "mdnsHostname", "mdnsStartAttempts",
        "mdnsStartSuccesses", "mdnsStartFailures",
        "mdnsAutoRestartOnWiFiChange", "mdnsRuntimeResolutionVerified",
        "mdnsQueryRxInstrumented", "mdnsResponseTxInstrumented",
    ):
        assert key in status, f"/api/status missing V17 field: {key}"

    assert isinstance(status["mdnsStarted"], bool)
    assert status["mdnsHostname"] == "sd-canbus-logger.local"
    assert status["mdnsAutoRestartOnWiFiChange"] is False
    assert status["mdnsRuntimeResolutionVerified"] is False
    assert status["mdnsQueryRxInstrumented"] is False
    assert status["mdnsResponseTxInstrumented"] is False


def test_can_logging_status_schema():
    data = get_json("/api/logging")
    for key in (
        "active", "stopping", "rotating", "fileOpen", "file",
        "formatVersion", "recordSize", "maxFileSizeBytes", "maxRecords",
        "fileSizeMiB", "framesQueued", "framesWritten", "queueDepth",
        "queueDrops", "writeFailures",
    ):
        assert key in data, f"/api/logging missing field: {key}"
    assert all(isinstance(data[k], bool) for k in ("active", "stopping", "rotating", "fileOpen"))
    assert 1 <= int(data["fileSizeMiB"]) <= 64
    assert int(data["maxFileSizeBytes"]) == int(data["fileSizeMiB"]) * 1024 * 1024
    assert int(data["recordSize"]) > 0


@pytest.mark.parametrize(
    ("path", "array_key"),
    [
        ("/api/can-frames", "frames"),
        ("/api/events", "events"),
        ("/api/http-errors", "errors"),
        ("/api/loop-events", "events"),
    ],
)
def test_history_endpoints_return_expected_json(path, array_key):
    data = get_json(path)
    assert isinstance(data, dict)
    assert array_key in data
    assert isinstance(data[array_key], list)


def test_diagnostics_endpoint():
    data = get_json("/api/diagnostics")
    assert isinstance(data, dict)
    assert "tests" in data
    assert isinstance(data["tests"], list)
    for item in data["tests"]:
        assert isinstance(item, dict)
        for key in ("id", "name", "state"):
            assert key in item


def test_diagnostic_capture_status():
    data = get_json("/api/diag-capture/status")
    for key in ("pending", "writing", "automatic", "requests", "completed", "failures"):
        assert key in data


def test_verbose_status_schema():
    data = get_json("/api/verbose")
    for key in ("enabled", "frozen", "records", "capacity", "total", "overwritten"):
        assert key in data
    assert isinstance(data["enabled"], bool)
    assert isinstance(data["frozen"], bool)


def test_sd_directory_listing():
    # Read-only listing. Firmware returns 503 if capture or SD activity blocks inspection.
    response = session.get(f"{BASE_URL}/api/files", params={"path": "/diag"}, timeout=TIMEOUT)
    assert response.status_code == 200, (
        "GET /api/files?path=/diag requires mounted/idle SD and no active capture; "
        f"got HTTP {response.status_code}: {response.text[:500]}"
    )
    data = response.json()
    assert data.get("path") == "/diag"
    assert isinstance(data.get("entries"), list)
    for entry in data["entries"]:
        assert all(k in entry for k in ("name", "directory", "size"))


def test_invalid_logging_config_is_rejected_without_changing_setting():
    before = get_json("/api/logging")
    response = session.post(
        f"{BASE_URL}/api/logging/config",
        data={"fileSizeMiB": "0"},
        timeout=TIMEOUT,
    )
    assert response.status_code == 409, (
        f"Expected HTTP 409 for invalid 0 MiB setting, got "
        f"{response.status_code}: {response.text[:500]}"
    )
    after = get_json("/api/logging")
    assert after["maxFileSizeBytes"] == before["maxFileSizeBytes"]
    assert after["fileSizeMiB"] == before["fileSizeMiB"]


@pytest.mark.skipif(
    os.getenv("LOGGER_RUN_SD_TEST", "0") != "1",
    reason="Set LOGGER_RUN_SD_TEST=1 to run the SD write/append/readback test",
)
def test_sd_write_readback():
    # This endpoint performs an actual SD write/append/readback test.
    response = session.get(f"{BASE_URL}/api/test", timeout=max(TIMEOUT, 30))
    assert response.status_code == 200, (
        f"SD test failed: HTTP {response.status_code}: {response.text[:500]}"
    )
    data = response.json()
    assert data.get("sdReady") is True


@pytest.mark.skipif(
    os.getenv("LOGGER_EXERCISE_CAN_LOGGING", "0") != "1",
    reason="Set LOGGER_EXERCISE_CAN_LOGGING=1 to create and finalize a CAN capture",
)
def test_can_capture_start_stop():
    # Destructive to SD contents in the sense that it creates a new capture file.
    # It does not delete existing files. Always attempts stop after a successful start.
    before = get_json("/api/logging")
    assert not before["active"] and not before["stopping"] and not before["rotating"], (
        "Refusing to start capture because logger is not stopped"
    )

    started = session.post(f"{BASE_URL}/api/logging/start", timeout=TIMEOUT)
    assert started.status_code == 200, (
        f"Could not start capture: HTTP {started.status_code}: {started.text[:500]}"
    )
    try:
        state = started.json()
        assert state.get("active") is True
        assert state.get("file")
    finally:
        stopped = session.post(f"{BASE_URL}/api/logging/stop", timeout=max(TIMEOUT, 30))
        assert stopped.status_code == 200, (
            f"Could not stop/finalize capture: HTTP {stopped.status_code}: "
            f"{stopped.text[:500]}"
        )
        final_state = stopped.json()
        assert final_state.get("active") is False
        assert final_state.get("stopping") is False
def test_faults_endpoint_schema():
    data = get_json("/api/faults")

    assert isinstance(data, dict)

    for key in (
        "bootId", "bootIdPersistent", "activeCount",
        "queueCount", "queueDrops", "logReady",
        "logWrites", "logWriteFailures", "active", "events",
    ):
        assert key in data, f"/api/faults missing field: {key}"

    assert isinstance(data["active"], list)
    assert isinstance(data["events"], list)
    assert isinstance(data["activeCount"], int)
    assert isinstance(data["queueCount"], int)