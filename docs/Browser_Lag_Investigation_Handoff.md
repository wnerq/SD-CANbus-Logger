# Browser Lag Investigation Handoff

## Problem statement

After V17, browser interactions became very slow or unusable. The root page
(`GET /`) appears blank, then times out. Small JSON API routes generally work.
The current running device reports V19. The immediate goal is to determine why
the ESP32 does not deliver its 53 KB dashboard response and whether the failure
is in the firmware's socket write path, the Wi-Fi/TCP path, or the receiving
client.

## Confirmed findings

- The problem reproduces through both the logger's infrastructure STA address
  (`192.168.1.204`) and its AP (`192.168.4.1`). During the AP capture, status
  reported one AP client and the PC had `192.168.4.2/24`, gateway
  `192.168.4.1`.
- Small `/api/status` responses worked on the AP. They were about 4.8 KB and
  usually took tens of milliseconds; one status request was slower during the
  run, but status polling remained possible during root failures.
- Five AP root probes received HTTP 200 headers with `Content-Length: 53606`,
  then the socket closed before the client read any response-body bytes. Each
  probe ended in about 7.74–8.00 seconds.
- Device root timing separated page construction from `server.send()`:
  - HTML build: about 10.9–11.1 ms.
  - Whole response send: about 7.63–7.87 seconds during the five-probe run;
    the since-boot maximum was about 10.16 seconds.
  - Constructed body: 53,606 bytes.
- A separate STA probe once received 5,744 bytes before the connection closed.
  The AP probes received zero bytes. The client-side symptoms vary, but both
  network paths show the same long device-side send stall.
- Existing diagnostic history shows root requests producing loop-duration
  stalls on the same order as the root response-send time. HTTP error history
  remained empty because the firmware emitted a 200 response.
- This points to the response write/delivery path rather than expensive
  dashboard construction. It does not by itself establish whether the ESP32
  socket accepted a partial write or whether accepted data was lost later in
  TCP/Wi-Fi/client delivery.

## Evidence files

Primary AP run:

- `tools/ap-diagnostic-20261205-150927/report.json` — five failed AP root
  responses, status snapshots, COM5 capture metadata, and request timings.
- `tools/ap-diagnostic-20261205-150927/verbose.csv` — bounded RAM diagnostic
  records exported before serial collection. It contains root build/send/body
  records for four of the five attempted root requests.
- `tools/ap-diagnostic-20261205-150927/DIAG_00041.CSV` — pre-reset SD snapshot
  downloaded after the run. It includes the HTTP maximum and retained verbose
  records. It confirms four root response writes around 7.63–7.87 seconds for
  53,606 bytes and root handler durations around 7.64–7.88 seconds.
- `tools/ap-diagnostic-20261205-150927/serial-diagnostics.txt` — serial output.
  It contains a fresh firmware startup banner immediately after COM5 opened.

The run's starting diagnostic capture status referenced `/diag/DIAG_00041.CSV`
from automatic loop-timing captures. The serial `diag capture` command created
`/diag/DIAG_00042.CSV`. Opening COM5 caused or coincided with a device reboot:
the serial output starts with the boot sequence, and uptime returned to about a
minute. This reset cleared the volatile HTTP/loop history after the AP probes.
The verbose CSV and DIAG_00041 snapshot were already saved before opening the
port, so the pre-reset root evidence remains available.

### Write-level measurements from the instrumented firmware

The V19 build `Dec 5 2026 15:25:06` was flashed over COM5. Serial status then
reported a failed root write:

- Header: 157/157 bytes accepted by `NetworkClient.write()` in 776,387 us.
- Body: 5,744/54,333 bytes accepted in 10,081,337 us.
- Root handler maximum: 10,870,224 us; maximum main-loop duration:
  11,793,984 us.

`WebServer::send()` still reports HTTP 200 because it ignores the short-write
return values. A controlled five-request STA sequence then showed intermittent
results: two complete responses, followed by three consecutive short writes.
On the failures the client received the same 5,744 bytes that the local socket
write accepted.

| STA attempt | Client bytes / declared | Total time | Socket body accepted / requested | Body write time |
| --- | ---: | ---: | ---: | ---: |
| 1 | 54,333 / 54,333 | 8.78 s | 54,333 / 54,333 | 0.91 s |
| 2 | 54,333 / 54,333 | 1.80 s | 54,333 / 54,333 | 1.75 s |
| 3 | 5,744 / 54,333 | 10.19 s | 5,744 / 54,333 | 10.06 s |
| 4 | 5,744 / 54,333 | 10.44 s | 5,744 / 54,333 | 10.25 s |
| 5 | 5,744 / 54,333 | 10.77 s | 5,744 / 54,333 | 10.43 s |

Evidence for this run is in `tools/ap-diagnostic-20261205-152939/`:

- `root-write-serial-status.txt` — exact header/body accepted byte counts and
  durations from serial status.
- `sta-root-repeat.json` — client byte counts and per-request socket counters.
- `DIAG_00047.CSV` — manual SD snapshot; it records the 10.87-second HTTP
  maximum and 11.79-second loop maximum. This snapshot predates the follow-up
  summary-field addition described below.

The collector's AP attempt in this folder did not run because the PC was no
longer associated with the logger AP. The earlier five-request AP failure used
the prior build. The current build's STA failures establish that the problem
is intermittent and not limited to AP access. A full local write count is not
proof of remote delivery: one complete STA response took 8.78 seconds overall
while the local body write took 0.91 seconds. Capture TCP sequence/ACK and
retransmission behavior next.

## Work in the workspace

- `docs/Browser_Lag_Instrumentation_Plan.md` describes the initial root-stage
  timing plan.
- `tools/collect-ap-diagnostics.ps1` runs AP probes, saves the verbose CSV, then
  optionally opens a supplied COM port and requests a serial `diag capture`.
  Because diagnostic capture writes a CSV under `/diag`, this is a read-only
  HTTP probe plus an intentional diagnostic SD write.
- The collector was fixed to recognize a new diagnostic snapshot by filename
  as well as completion-counter change. The counter can reset if opening the
  serial port reboots the device. It records a startup banner as evidence of a
  possible port-open reset.
- `src/main.cpp` and the synchronized Arduino `.ino` include root HTML-build
  time, whole-response-send time, body size, and root counters in status.
- New instrumentation has been added in `src/main.cpp`: a small `WebServer`
  subclass overrides the protected virtual `_currentClientWrite()`, calls the
  base implementation once, and returns its result unchanged. During `GET /`
  only, it records separate HTTP-header and HTML-body requested byte counts,
  locally accepted byte counts, and write durations. Status JSON and serial
  status expose the last values and duration maxima; verbose records retain the
  per-request values. The collector also includes these fields in status
  snapshots.
- The diagnostic SD snapshot summary has now been extended to include root
  header/body requested and accepted bytes plus write durations. This change
  compiles, but has not been flashed; the active device still runs build
  `Dec 5 2026 15:25:06`.

## Framework detail and interpretation

The installed Arduino-ESP32 `WebServer::send(code, type, String)` implementation
does the following:

1. Builds and writes the HTTP header through `_currentClientWrite()`.
2. Calls `sendContent()` for the body, which writes the body through the same
   method.
3. Ignores the returned byte counts in both cases.

`_currentClientWrite()` is protected and virtual, making a subclass a narrow
instrumentation point without patching or vendoring the framework. The base
method calls the active `NetworkClient.write()` once. Its return value is the
number of bytes accepted locally by the socket call; it is **not** proof that
the remote browser received or acknowledged those bytes. `NetworkClient.write`
retries socket sends and can return a partial count or zero. In the installed
framework source, it makes up to 10 writable-socket checks with a one-second
`select()` timeout, which matches the approximately 10-second short-write
cases.

Interpret the new observations this way:

| Header/body socket result | What it suggests |
| --- | --- |
| Body accepted count is short or zero; body-write duration is long | ESP32 socket/network write path is failing or blocked before accepting the whole body. |
| Header accepted count is short | Response framing itself is not fully accepted by the local socket. |
| Header and body counts are complete, but client receives zero/partial bytes | The local socket accepted data; inspect TCP acknowledgements, Wi-Fi transmit behavior, and the client path next. |
| Counts are complete and client receives the full body | The issue may be intermittent or tied to earlier client/session state; repeat on STA and AP. |

## Next steps

1. The socket-write instrumentation compiled and was flashed successfully.
   Normal non-root writes call the base implementation directly.
2. The flashed instrumented build uses 1,269,399 of 1,310,720 allowed flash
   bytes (96.8%), leaving about 41 KB. The latest source build with snapshot
   summary fields uses 1,270,787 bytes (97.0%), leaving about 40 KB.
3. Flash the latest build if the new SD snapshot-summary fields are needed on
   the device. The active device build is `Dec 5 2026 15:25:06`.
4. Run
   `tools/collect-ap-diagnostics.ps1 -SerialPort COM5` while the PC is on the
   logger AP. Close any serial monitor first. The collector exports verbose
   records before opening COM5; opening the port may reboot the ESP32, which is
   why the serial capture runs after the HTTP probes.
5. Analyze `httpRootLastHeaderAcceptedBytes` versus
   `httpRootLastHeaderRequestedBytes`, and corresponding body fields, plus
   `httpRootLastBodyWriteUs`. Compare these with client `bytesReceived` and
   `Content-Length` in `report.json`.
6. Capture a packet trace on the PC (for example with Wireshark) during STA
   and AP root requests. Inspect TCP sequence numbers, ACKs, duplicate ACKs,
   retransmissions, receive-window updates, and resets. Correlate them with the
   local accepted-byte count before changing response framing.

## Constraints and cautions

- The source tree has unrelated uncommitted project/test files. Preserve them;
  do not reset the worktree while continuing the investigation.
- The firmware running on the logger is V19 build `Dec 5 2026 15:25:06`.
  Confirm the build identifier after flashing because source/build and device
  state have not always matched during this investigation.
- Do not start CAN capture for this web-transfer diagnosis. The only intended
  SD mutation is the explicit `/diag/DIAG_*.CSV` diagnostic snapshot.
- The serial COM port may toggle ESP32 control lines and reboot the device.
  Preserve network/verbose evidence before opening it.

## V20 A/B result (Dec 8, 2026)

The user swapped to another physical logger that had been responsive on V17,
then flashed V19; the lag followed V19. This strongly points to firmware rather
than the original unit's hardware.

V20 is a controlled V19 variant. It preserves the root write instrumentation
and other V19 features but restores the prior `sendHttpResponse(200,
"text/html", page)` root response path instead of manually sending the body in
1,024-byte chunks with `serviceCooperativeTransfer()` between chunks. The user
flashed V20 manually and reports the dashboard is much more responsive.

Immediately after a root request, serial `web status` reported:

- Root requests/body: `1 / 54333 B`; status `200`.
- Header write: `157/157 B` in `1317 us`.
- Body write: `54333/54333 B` in `1917722 us`; two traced writes total,
  including the response header.
- Root build/send: `11347 / 1919966 us`.
- Last/max handler: `5078 / 1931357 us`.
- Loop last/max: `2999 / 1937998 us`; max gap `1938013 us`.
- Total requests: `25`; last route `/api/logging`; no active transfer.

This is the strongest evidence so far that the custom chunked root path is the
regression: V20 delivered the complete body locally and the user observed much
better responsiveness. The single-call path still occupies the synchronous
loop for about 1.94 seconds, so it improves the observed behavior without
making the transfer nonblocking. No matching V20 pcap or repeated probe set has
been provided yet; the test is not conclusive about client-side delivery.

For a fair comparison, repeat the same AP root probes against V20 and compare
all five body byte counts and elapsed times with V19. Keep the current source
and build identified as V20. The user prefers to perform firmware flashing
manually; do not initiate future flashes from the agent session.
