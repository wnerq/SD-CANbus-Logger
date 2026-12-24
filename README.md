# SD-CANbus-Logger

An ESP32-based, standalone CAN bus data logger with Wi-Fi connectivity, microSD storage, and a browser-based management interface.

**Current firmware:** V23  
**Project status:** Active development; core CAN capture, SD file management, web control, and diagnostic functions are implemented.  
**Hardware target:** SD-CANbus-Logger ESP32-based CAN logger board  
**Microcontroller:** ESP32-D0WD-V3, reported revision 301  
**Firmware framework:** Arduino-ESP32  
**Known development environment:** Arduino IDE 1.8.19, ESP32 Arduino Core 3.3.11, ESP-IDF 5.5.5

**Demo/Simulator:** https://wnerq.github.io/SD-CANbus-Logger/

---

## 1. Project Overview

SD-CANbus-Logger records CAN bus traffic to a microSD card using the ESP32 native TWAI peripheral. It is designed to operate as a standalone logger while providing local Wi-Fi access for configuration, monitoring, file retrieval, and diagnostics. This means you've already got the app installed - just use your preferred web browser!

The implementation has been developed incrementally, with an emphasis on observability, bounded resource use, recoverability, and keeping CAN reception independent of slower SD and network operations.

### Current capabilities

- Wi-Fi access point (AP) plus infrastructure Wi-Fi station (STA) operation.
- Persistent infrastructure Wi-Fi credentials stored in ESP32 non-volatile storage.
- Browser-based dashboard and management interface.
- Serial command interface and system status reporting.
- ESP32 TWAI CAN reception, initially configured for listen-only operation.
- Buffered binary CAN capture to microSD.
- Configurable capture file size limit, with file rotation.
- Capture start/stop controls and capture/session status reporting.
- SD card status, storage accounting, and write/readback testing.
- Browser-based file listing and log-file download/deletion.
- System, memory, Wi-Fi, SD, CAN, HTTP, and timing diagnostics.
- Bounded diagnostic event history and persistent diagnostic/fault records.
- Wi-Fi event instrumentation and mDNS lifecycle diagnostics.
- mDNS hostname configuration for convenient network access.

V17 has been exercised using an automated API test sequence. Sixteen of sixteen tests passed, including dashboard/status access, Wi-Fi and mDNS status fields, diagnostic history, SD write/readback, and CAN capture start/stop. The CANalyzer test setup was checked with CAN traffic transmitting and stopped. These results validate the tested control paths; they do not constitute a sustained-load or endurance qualification, nor do they independently validate every captured frame in a long-duration log.

## 2. Hardware

### Target hardware

| Component | Description |
|---|---|
| Development board | SD-CANbus-Logger ESP32-based board |
| Microcontroller | ESP32-D0WD-V3 |
| Reported chip revision | 301 |
| CPU | Dual-core Xtensa LX6, 240 MHz |
| Flash | 8 MB reported physical capacity |
| Wireless | 2.4 GHz Wi-Fi |
| CAN controller | ESP32 native TWAI peripheral |
| CAN transceiver | Onboard CAN transceiver |
| Storage | Onboard microSD interface |
| USB | USB-C development/programming connection |

### Hardware pin assignments

| Function | ESP32 GPIO |
|---|---:|
| SD chip select | GPIO 13 |
| SD SPI clock (SCK) | GPIO 14 |
| SD SPI MOSI | GPIO 15 |
| SD SPI MISO | GPIO 2 |
| CAN RX | GPIO 26 |
| CAN TX | GPIO 27 |

The SD interface uses SPI at 4 MHz. CAN RX/TX are connected to the ESP32 TWAI peripheral.

### SD card

The firmware uses the Arduino-ESP32 `SD` library. A 256 GB microSD card has been mounted and exercised successfully. A representative report showed approximately:

- Card capacity: 244,016 MB
- Filesystem capacity: 243,955 MB

Actual reported capacity and available space depend on the card and filesystem.

The firmware includes SD status reporting and a write/append/readback test. Use a compatible FAT-formatted card. **Do not assume that the firmware formats an inserted card:** in-firmware formatting is not documented as an implemented V17 function. Prepare or format the card using a computer unless a later firmware revision explicitly adds and documents formatting support.

## 3. Software Requirements

### Known development environment

| Software | Version / setting |
|---|---|
| Arduino IDE | 1.8.19 |
| ESP32 Arduino Core | 3.3.11 |
| ESP-IDF | 5.5.5 |
| Target board selection | ESP32 Dev Module |
| CPU frequency | 240 MHz |
| Flash mode | QIO |
| Flash frequency | 80 MHz |

The sketch uses standard ESP32 Arduino libraries, including:

- `WiFi.h`
- `WebServer.h`
- `FS.h`
- `SD.h`
- `SPI.h`
- `Preferences.h`
- `ESPmDNS.h`
- ESP32 TWAI driver interfaces

No additional third-party library installation is currently documented as required.

## 4. Getting Started

### Hardware preparation

1. Prepare a microSD card with a compatible FAT filesystem.
2. Insert the card into the logger.
3. Connect the board to a computer using USB-C.
4. Open the Arduino IDE.

### Firmware installation

1. Clone or download this repository.
2. Open `SD-CANbus-Logger.ino` in Arduino IDE.
3. Select the ESP32 Dev Module board configuration.
4. Verify the build configuration against the software requirements above.
5. Select the appropriate serial port.
6. Compile and upload the firmware.
7. Open the Serial Monitor at the baud rate configured in the sketch.

On startup, the firmware initializes the network interfaces, SD storage, CAN/TWAI interface, web server, and diagnostic instrumentation. Check the startup report and `status` output for the actual state of each subsystem; a successful boot does not by itself establish that the CAN bus is receiving traffic or that mDNS name resolution works on every client network.

## 5. Network Access

### Logger access point

The logger starts its own Wi-Fi access point. The AP is intentionally retained when infrastructure Wi-Fi is connected, providing a local recovery path if the router connection is unavailable.

| Setting | Value |
|---|---|
| SSID | `SD-CANbus-Logger` |
| Password | `CANlogger01` |
| Default AP address | `192.168.4.1` |

Connect a phone or computer to the access point and browse to:

`http://192.168.4.1/`

### Infrastructure Wi-Fi

Infrastructure Wi-Fi credentials are stored in ESP32 NVS. Use the serial interface to configure or manage the connection (see the serial command help for the exact syntax supported by the installed firmware).

After a successful connection, the firmware reports the assigned DHCP address. The browser interface can be reached through either the AP address or the infrastructure address, for example:

`http://192.168.1.160/`

The actual infrastructure address depends on the network and DHCP configuration.

### mDNS hostname

The configured hostname is:

`http://sd-canbus-logger.local/`

mDNS is intended to provide name-based access on networks that support multicast DNS. **V17 adds Wi-Fi event and mDNS lifecycle diagnostics, but successful hostname resolution has not been consistently verified.** Use the numeric AP or STA IP address when the hostname does not resolve. The firmware does not currently expose low-level mDNS packet receive/transmit counters through the public Arduino API, so diagnostics should not be interpreted as proof that a client query was received or a response was transmitted.

### Network security

The AP password shown above is the firmware's documented default. Change it if the firmware provides a supported configuration mechanism, and do not expose the logger's AP or management interface to an untrusted network. Do not publish Wi-Fi credentials, private network information, or diagnostic output containing sensitive details when submitting issues.

## 6. CAN Interface and Capture

The logger uses the ESP32 native TWAI peripheral and the board's onboard CAN transceiver. The ESP32's native TWAI controller communicates with the onboard CAN transceiver through two digital logic signals: TX (GPIO27) and RX (GPIO26). The transceiver converts these signals to and from the differential CAN_H/CAN_L physical bus interface. The current documented CAN configuration uses:

| Setting | Value |
|---|---|
| CAN RX | GPIO 26 |
| CAN TX | GPIO 27 |
| Example/validated bitrate | 250 kbit/s |
| Initial operating mode | Listen-only |

The bitrate shown is a validated test configuration, not a claim that the firmware automatically detects the bus bitrate. Configure the logger for the bitrate of the connected CAN network.

### Capture operation

CAN frames are received independently of the browser interface and written to microSD through a buffered logging path. The firmware reports capture state and CAN/logging statistics, including receive and queue/write-drop information.

The browser interface provides controls to start and stop capture and displays current logging status. Stop capture before removing the card or performing file operations that require the active file to be closed.

### Binary log files and rotation

CAN captures are stored as binary log files. The documented record format is V1 with a 22-byte record size.

The maximum capture-file size is configurable from 1 MiB to 64 MiB. When a file reaches its configured limit, the logger rotates to another file rather than requiring the capture session to stop. The configured limit is persisted by the firmware.

The active capture file must not be treated as a completed file while capture is running. File operations and configuration changes that could interfere with an active capture are restricted by the firmware/UI.

The binary format is intended for efficient recording. A general-purpose decoder or CAN database (DBC) interpretation tool is not documented as part of the current browser interface.

## 7. Browser Interface

The browser interface is the primary operational interface for status monitoring and routine logger control.

Current interface areas include:

### Dashboard

- Firmware and system status.
- AP and STA network state and addressing.
- SD card state, capacity, and usage.
- CAN interface and capture state.
- Runtime, memory, and diagnostic information.
- Health and event information.

### CAN logging controls

- Start and stop CAN capture.
- View capture state and logging statistics.
- Configure the maximum file size within the supported 1–64 MiB range.
- View the persisted configuration reported by the firmware.

The maximum-file-size setting is not intended to be changed while capture is active, stopping, or rotating.

### Files & Tools

- View files in the supported log directory.
- Download completed log files.
- Delete eligible files through an explicit confirmation flow.
- Run the SD write/append/readback test.
- Review SD capacity and storage information.

The active log file is not an ordinary completed-file download/delete target. Stop capture before attempting operations on files that are still being written. Keep the SD card inserted and mounted during file operations.

### Diagnostics

The web interface exposes status and diagnostic information through HTTP API routes. The API is useful for automated checks, but endpoint details and response fields are firmware-version-specific; use the running firmware's Help/About information and the source code as the authoritative interface definition.

Known V17 routes include:

| Endpoint | Purpose |
|---|---|
| `/` | Main browser interface |
| `/api/status` | System and subsystem status |
| `/api/faults` | Active fault state and diagnostic event information |

The `/api/faults` response includes active/event information and associated metadata such as boot identity and counts. It should not be assumed to return a field named `faults`.

## 8. Serial Command Interface

The serial interface provides command access to system status, network management, SD testing, and diagnostics. The exact command set can evolve between firmware revisions.

Start with:

```text
help
status
```

Use the command help printed by the running V17 firmware as the authoritative list of supported commands and syntax. Relevant command families include:

- System status and help/about information.
- Wi-Fi status, connect, disconnect, and credential management.
- SD write/readback testing.
- Diagnostic event and checkpoint inspection.
- mDNS status and diagnostic inspection.

V16/V17 added mDNS lifecycle and Wi-Fi event diagnostics, including an `mdns status` command. Do not assume that commands from older README revisions remain unchanged.

## 9. Diagnostics and Instrumentation

Diagnostic visibility is a core design objective. Instrumentation is intended to make failures observable before attempting performance changes or adding architectural complexity.

### System and memory

System reporting includes firmware identity, build information, chip details, uptime/reset information, and memory measurements. Memory diagnostics include free heap, minimum free heap, largest free heap block, and fragmentation indicators where available.

The fragmentation indicator, when reported, is a diagnostic ratio based on the largest free block relative to total free heap. It is not a complete measure of allocator health.

### Wi-Fi and mDNS

Network diagnostics include AP/STA state, addressing, connection/disconnection information, and Wi-Fi event history.

V16 added mDNS lifecycle instrumentation. V17 changed the Wi-Fi/mDNS behavior and diagnostics:

- Automatic mDNS teardown/restart in response to Wi-Fi changes was removed.
- A bounded Wi-Fi event queue records relevant network events.
- Wi-Fi event information is exposed through status/diagnostic interfaces.
- mDNS status and hostname are reported.

These records help establish what the firmware observed about interface state and lifecycle behavior. They do not prove that an mDNS query reached the ESP32 or that a response reached a client. Low-level packet counters are not available through the public Arduino API used by this firmware, and end-to-end `.local` name resolution remains an open verification item.

### SD storage

SD diagnostics include mount state, card type/capacity, filesystem capacity and usage, and write/readback test results. Logging statistics include relevant write and queue/drop information.

### CAN and logging

CAN/logging status includes interface state, capture state, receive and logging counters, and queue/drop information. These counters are important when assessing whether the logger can sustain a given bus load and SD write workload.

### HTTP and timing

The firmware tracks HTTP activity and error information, as well as main-loop timing. These measurements help identify interactions between web requests, SD operations, and time-sensitive CAN reception.

### Diagnostic events and fault records

The firmware maintains bounded diagnostic histories rather than allowing event collection to consume unbounded memory. Diagnostic/fault information is available through the serial and browser interfaces. The `/api/faults` endpoint provides active state and event information, along with boot and count metadata.

Diagnostic history is evidence of events observed by the firmware; it is not a substitute for external bus analysis or a complete trace of every low-level network packet.

## 10. Verification Status and Known Limitations

### V17 verification

The V17 API test sequence completed with **16/16 tests passing**. The test sequence covered:

- Dashboard and status access.
- Wi-Fi and mDNS status fields.
- Diagnostic/fault history access.
- SD write/readback operation.
- CAN capture start and stop.
- Tests with CANalyzer traffic transmitting and stopped.

This establishes that the tested API and control paths worked in that test setup. It does not establish long-duration reliability, maximum sustainable bus load, zero frame loss, or correctness of every record in a large capture file.

### Known limitations / open verification items

- **mDNS resolution:** The hostname `sd-canbus-logger.local` is reported by the firmware, but end-to-end name resolution remains intermittent/unverified. Use the numeric IP address when necessary.
- **mDNS packet visibility:** The current implementation cannot provide low-level query-received/response-transmitted counters through the public Arduino API in use.
- **Long-duration logging:** V17 API/control-path tests are not an overnight or endurance qualification.
- **Capture integrity under load:** Sustained bus-load testing and independent validation of captured file contents remain necessary.
- **SD formatting:** In-firmware card formatting is not documented as an implemented V17 feature; prepare the card externally.
- **Time synchronization/timestamps:** Do not assume NTP synchronization or calendar timestamps are available unless confirmed in the running firmware's status/help and log-format documentation.

## 11. Development Status and Roadmap

The project is developed incrementally. Reliability, diagnostic coverage, and measured behavior take priority over adding features quickly.

### Implemented by V17

- [x] ESP32 startup and system identification.
- [x] Wi-Fi AP + STA operation.
- [x] Persistent infrastructure Wi-Fi credentials.
- [x] Browser dashboard and HTTP API.
- [x] Serial command interface.
- [x] SD initialization and write/append/readback verification.
- [x] CAN/TWAI initialization and reception.
- [x] Buffered binary CAN capture.
- [x] Capture start/stop controls.
- [x] Configurable 1–64 MiB file-size limit.
- [x] Automatic log-file rotation.
- [x] Browser file listing, download, and eligible-file deletion.
- [x] System, memory, Wi-Fi, SD, CAN, HTTP, and timing diagnostics.
- [x] Bounded diagnostic event history and fault reporting.
- [x] mDNS lifecycle and Wi-Fi event instrumentation.
- [x] V17 API/control-path test sequence (16/16 passing).

### Remaining work / areas for validation

- [ ] Complete sustained-load and overnight CAN logging validation.
- [ ] Quantify CAN frame loss and queue/write-drop behavior under representative bus loads.
- [ ] Independently validate binary capture contents and record integrity over long sessions.
- [ ] Continue investigation of intermittent mDNS hostname resolution, using the new lifecycle and Wi-Fi event instrumentation.
- [ ] Add or confirm lower-level mDNS packet observability if a suitable supported implementation is identified.
- [ ] Add SD card formatting support, with explicit destructive-operation confirmation and clear failure reporting.
- [ ] Confirm whether NTP synchronization and calendar-based log timestamps are implemented; otherwise define and implement them.
- [ ] Continue improving operational diagnostics and recovery based on measured test results.

Potential future enhancements include CAN filtering, DBC support, live message decoding, and additional export/analysis tools. These are exploratory ideas, not commitments for the next firmware release.

## 12. Contributing and Reporting Issues

Useful areas for contribution include:

- CAN reception and sustained-load validation.
- SD filesystem reliability and file integrity.
- Binary log parsing and analysis tools.
- Browser interface and operational workflow improvements.
- Wi-Fi and mDNS reliability.
- Diagnostic instrumentation.
- Long-duration testing.

### Contribution guidelines

1. Keep changes focused and explain their purpose.
2. Preserve working functionality unless a change is intentional and documented.
3. Keep CAN reception independent of SD writes, network servicing, and diagnostic work.
4. Use bounded buffers and histories where practical.
5. Record failures and dropped data explicitly; do not silently discard errors.
6. Tie performance claims to measured results.
7. Document new serial commands, browser endpoints, and configuration settings.

### Reporting issues

When reporting a problem, include:

- Firmware version and build timestamp.
- Board and microcontroller details.
- Arduino Core and ESP-IDF versions.
- SD card make, capacity, and filesystem.
- CAN bitrate and approximate bus load, where relevant.
- Relevant serial output and diagnostic/fault records.
- Steps to reproduce the issue.
- Whether the problem occurs through serial, browser, CAN capture, or more than one interface.

Remove Wi-Fi passwords and other sensitive information before sharing logs.

## 13. Development Philosophy

1. **Establish reliability before complexity.** Verify hardware and supporting infrastructure before introducing additional features.
2. **Instrument before optimizing.** Capture useful diagnostic data before making performance changes.
3. **Avoid blocking operations in time-critical paths.** CAN reception must remain independent of SD writes and network servicing.
4. **Make failures visible.** Track errors, timeouts, dropped frames, and resource limitations.
5. **Keep recovery available.** The local access point should remain available even when infrastructure Wi-Fi fails.
6. **Prefer evidence over assumptions.** Tie technical conclusions to observed behavior and reproducible tests.
7. **Keep the implementation maintainable.** Prefer straightforward, bounded, well-documented code over unnecessary architectural complexity.

---

## 14. Repository Structure

The project is maintained as a single-sketch Arduino project:

```text
SD-CANbus-Logger/
└── Arduino/
    └── SD-CANbus-Logger/
        └── SD-CANbus-Logger.ino
```

The `.ino` file is the primary firmware source. Firmware version identifiers (V01, V02, etc.) identify development milestones; Git commits provide the authoritative source history.

## License

MIT License

Copyright (c) 2026 J

Permission is hereby granted, free of charge, to any person obtaining a
copy of this software and associated documentation files (the
“Software”), to deal in the Software without restriction, including
without limitation the rights to use, copy, modify, merge, publish,
distribute, sublicense, and/or sell copies of the Software, and to
permit persons to whom the Software is furnished to do so, subject to
the following conditions:

The above copyright notice and this permission notice shall be included
in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED “AS IS”, WITHOUT WARRANTY OF ANY KIND, EXPRESS
OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY
CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,
TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE
SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
