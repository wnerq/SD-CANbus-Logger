# Browser Lag Instrumentation Plan

## Goal

Find where dashboard requests spend time on firmware after V17, especially the
root page (`GET /`). Existing V19 evidence points to the root response path:
requests have stopped after 5,587 of 52,878 bytes at about 10 seconds, and the
device recorded a root handler maximum near 10.16 seconds. Status JSON currently
takes about 18 ms to build and 4 ms to send in a recorded sample. The running
device and workspace source may not be the same build, so collect measurements
from a known build before attributing the regression to a change.

The first instrumentation pass should use the existing bounded diagnostic ring
and status diagnostics. It should not change request scheduling, page content,
polling, or transfer behavior. First measure the stages; optimize only after
the data identifies the slow stage.

## Existing instrumentation to retain

- `recordHttp()` records handler duration and route, with last/max route and
  duration in `/api/status`.
- Loop timing records show long main-loop stalls and the associated HTTP route
  in `/api/loop-events`.
- Status JSON has a timing breakdown for JSON construction and response send.
- The verbose diagnostic recorder is bounded in RAM and exports through
  `/download-verbose`.
- `webTransferLastDurationMs` covers cooperative SD and verbose transfers, but
  does not currently describe ordinary `server.send()` responses such as `/`.

These signals are useful but do not split root-page construction from sending.
The route maximum is cumulative since boot, and a loop event records the route
associated with a pause rather than individual response stages.

## Instrumentation additions

### 1. Split root request timing

In `handleRoot()`, record separate elapsed times for:

1. HTML construction (`htmlPage()`).
2. Response delivery (`server.send(...)`).
3. Total handler time, preserving the existing `recordHttp()` measurement.

Also record the constructed body length in bytes. Record all durations in
microseconds and the body length in bytes. Use unsigned 32-bit values and
existing diagnostic record types. A future reviewer should be able to tell
whether time was spent building the page or blocked while sending it.

### 2. Preserve event context

Associate stage measurements with the root route using the existing route hash
and HTTP status context. Prefer a compact event record or distinct stable
diagnostic record IDs for `ROOT_HTML_BUILD_US`, `ROOT_RESPONSE_SEND_US`, and
`ROOT_BODY_BYTES`. Do not store dynamic strings per sample. Keep the existing
bounded ring behavior and ensure recording remains disabled unless verbose
recording is enabled, except for already-existing last/max HTTP counters.

### 3. Add useful summary counters

Expose root-specific last and maximum values in `/api/status` (or the existing
HTTP diagnostics view): build duration, send duration, body bytes, and status.
This makes a quick check possible without exporting the full verbose CSV.
Clarify in field names/help text that these values are since boot and that
maxima are not reset by reading status.

Do not add per-request logging to Serial or persistent SD writes. Do not expand
the diagnostic ring with a sample for every loop or chunk; only add bounded
per-request measurements.

### 4. Browser-side measurement (optional follow-up)

If device-side `server.send()` time is low while the browser still receives an
incomplete page, add a small browser diagnostic that records `performance`
navigation/resource timing for `/` and reports it through the existing
`/api/client-error` path only on failure or an explicitly requested probe.
Avoid a continuous telemetry loop. The browser measurement can help separate
device send duration from client-observed transfer duration, but cannot by
itself establish where a dropped connection occurred.

## Measurement procedure

1. Build and flash a firmware image with an unambiguous version/build label.
   Record the image identifier and verify `/api/status` reports it.
2. Confirm capture is stopped. Do not run SD write tests or hardware diagnostics
   during the timing run.
3. Read `/api/status`, `/api/loop-events`, and `/api/verbose` to capture the
   baseline counters and ensure verbose recording is stopped.
4. Enable verbose recording using `/api/verbose/start`. Fetch `/` once from a
   single client and save client-observed status, duration, byte count, and any
   incomplete-transfer error. Repeat five times with a short pause between
   requests.
5. Fetch `/api/status` five times as a control. Then make a bounded concurrent
   burst (for example, five clients issuing three status requests each). Avoid
   concurrent root requests initially; use them only if normal browsing needs
   an explicit contention comparison.
6. Export `/download-verbose`, stop verbose recording, and retrieve the final
   `/api/status` and `/api/loop-events` snapshots. Verify verbose recording is
   disabled after collection.
7. Repeat from the AP address and the infrastructure STA address if both are
   available. Keep client, browser, signal conditions, and firmware build
   constant for comparisons.

The root route body is about 53 KB in the observed build. Treat an incomplete
body as a failed transfer even if the server initially returned HTTP 200.
Keep request timeouts long enough to observe the device's existing roughly
10-second stall, but do not retry automatically during a sample.

## How to read the results

| Observation | Likely area to investigate next |
| --- | --- |
| HTML build time is high; send time is low | `htmlPage()` assembly, `String` allocation/copying, heap fragmentation |
| HTML build time is low; send time is high | synchronous socket send, Wi-Fi/TCP backpressure, client receive behavior |
| Both stage times are low; client sees a truncated body | connection closure, HTTP framing, transport path, or client-side timeout |
| API and root send times rise together under load | main-loop request serialization or Wi-Fi contention |
| Only `/api/files` or file routes are slow | SD access, directory size, or SD operation locking |
| Device timings are low on AP but high on STA (or vice versa) | interface-specific network path or signal/link behavior |

The existing 10-second route duration alone does not prove that HTML generation
is expensive. The decisive comparison is root build time versus root response
send time, paired with client-observed bytes and duration.

## Acceptance criteria

- `/api/status` exposes root build/send/body last and max values.
- Verbose export contains bounded per-root-request stage records with route and
  status context.
- Diagnostics can distinguish page construction delay from synchronous send
  delay without generating serial spam or SD writes.
- The measurement procedure can reproduce or rule out root transfer stalls on
  a known firmware build and compare root requests with API controls.
- No performance behavior is changed as part of this instrumentation-only
  step.

## Follow-up decision

After collecting stage timings, decide whether the next change should address
page construction, response delivery, HTTP framing/connection closure, or
network/client conditions. If the `server.send()` measurement remains opaque,
then consider a separately reviewed chunked root response with per-chunk
counts/timing, or client-side navigation timing. Avoid that complexity unless
the first pass leaves the cause unresolved.
