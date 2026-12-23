# SD-CANbus-Logger API smoke tests (V17)

A local `pytest` suite that exercises the HTTP API of the SD-CANbus-Logger
firmware. The default tests are intended to be non-destructive: they read API
state, inspect `/diag`, and submit an invalid file-size setting to verify that
the firmware rejects it without changing the persisted value.

## Requirements

- Python 3.10+
- PC connected to the logger's Wi-Fi AP or the same LAN as its STA interface
- Logger powered, firmware V17 flashed, SD card mounted

## Install and run

```bash
py -m venv .venv
.venv\\Scripts\\activate
python -m pip install -r requirements.txt
pytest -v
```

Default target: `http://192.168.4.1` (logger AP).

For the infrastructure Wi-Fi interface, substitute the logger's current
STA address:

```powershell
$env:LOGGER_BASE_URL = "http://<LOGGER_STA_IP>"
pytest -v
```

Environment variables:

| Variable | Default | Purpose |
|---|---|---|
| `LOGGER_BASE_URL` | `http://192.168.4.1` | Base URL of logger |
| `LOGGER_TIMEOUT` | `8` | Per-request timeout in seconds |
| `LOGGER_EXPECTED_FIRMWARE` | `V17` | Expected firmware; use `any` to disable version pin |
| `LOGGER_RUN_SD_TEST` | `0` | Set to `1` to execute `/api/test` (SD write/readback) |
| `LOGGER_EXERCISE_CAN_LOGGING` | `0` | Set to `1` to create and finalize a CAN capture |

Examples:

```powershell
# Run against a different address and accept any firmware version
$env:LOGGER_BASE_URL = "http://<LOGGER_STA_IP>"
$env:LOGGER_EXPECTED_FIRMWARE = "any"
pytest -v

# Include SD write/readback test
$env:LOGGER_RUN_SD_TEST = "1"
pytest -v

# Include a CAN capture start/stop cycle (creates a new file)
$env:LOGGER_EXERCISE_CAN_LOGGING = "1"
pytest -v
```

## Test coverage

- Dashboard HTML endpoint (`GET /`)
- `/api/status`: required core fields, expected firmware, Wi-Fi and V17 mDNS fields
- `/api/logging`: CAN capture state and file-size configuration schema
- CAN frames, event history, HTTP errors, loop events, faults
- Hardware diagnostics, diagnostic-capture status, verbose recorder status
- Read-only `/api/files?path=/diag` listing
- Negative validation of `fileSizeMiB=0` and verification that the setting is unchanged
- Optional SD write/readback test
- Optional CAN capture start/stop/finalization test

## Important interpretation limits

- The mDNS assertions validate what firmware reports about responder setup and
  configuration. They do **not** prove that a Windows/Linux client can resolve
  `sd-canbus-logger.local`. Runtime resolution must be tested separately from
  the client machine using an mDNS-capable resolver.
- The suite uses HTTP by IP address. It does not test DNS-SD/mDNS packet exchange.
- `GET /api/test` writes to the SD card. It is skipped unless explicitly enabled.
- The optional CAN test creates a new log file on the SD card. It is skipped
  unless explicitly enabled. It does not delete existing files.
- A cloud-hosted CI runner generally cannot reach a logger on a private Wi-Fi
  network. Run this suite locally or on a self-hosted runner on the same LAN.
- This is an API smoke/regression suite, not a full hardware qualification test.
