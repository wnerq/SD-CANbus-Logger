/*
  SD-CANbus-Logger.ino
  Firmware: V23

  Project: SD-CANbus-Logger
  Target: ESP32-D0WD-V3-based CAN logger hardware
  Framework target: Arduino-ESP32 3.3.x / ESP-IDF 5.x

  V23 purpose:
    - Keep dashboard HTML in flash and stream it without a page-sized heap
      String, preventing empty root responses under heap pressure.
    - Preserve V22 OBD-II support and receive queue handling.

  V18 purpose:
    - Preserve V17 infrastructure and add controlled CAN transmission.
    - Add one-shot/cyclic frame transmission, validation, self-reception, and
      no-ACK bench-test mode, returning to listen-only when TX stops.
    - Record successful transmitted frames in V2 captures using a direction bit.
    - Add the CAN Transmit page and independent Add Frame configuration panels.

  V17 purpose:
    - Preserve V16 CAN logging, rotation, file management, and transfer behavior.
    - Stop automatically destroying/recreating the mDNS responder when AP/STA
      interfaces or addresses change; retain the responder and HTTP service.
    - Record AP/STA lifecycle events through a bounded callback-to-loop queue.
    - Expose build-time mDNS AP/STA netif configuration and event telemetry.
    - Continue to report query/response visibility limitations honestly.
    - Use one firmware version definition across serial, API, and browser Help/About.

  V16 purpose:
    - Treat intermittent mDNS hostname resolution as a known, unresolved issue.
    - Add persistent mDNS lifecycle/interface diagnostics and bounded telemetry.
    - Report query/response visibility limitations instead of implying runtime health.
    - Use one firmware version definition across serial, API, and browser Help/About.

  V14 purpose:
    - Preserve V13 configurable, persistent binary CAN capture-file rotation.
    - Add safe per-file deletion in /diag through the Files & Tools page.
    - Improve file-size setting placement, saved-value feedback, and capture-state
      locking so the setting cannot be edited while capture is active.
    - Preserve queued CAN records across file rotation and continue capture.

  V11 purpose:
    - Add independent always-on diagnostic event history and SD snapshot capture.
    - Add manual browser capture and automatic threshold/fault-triggered capture.
    - Write diagnostic snapshots incrementally when CAN logging is stopped.

  V10 purpose:
    - Release the diagnostic test lock after LED operator confirmation.
    - Exercise red, green, and blue LED channels in a sequential visual test.
    - Add a common user-initiated hardware diagnostic test registry and result model.
    - Expose the same test services through serial commands and browser APIs/UI.
    - Provide LED visual confirmation, SD read/write verification, CAN activity
      observation, and AP/STA Wi-Fi checks.
    - Organize the browser interface into focused pages with page-aware polling.
    - Shorten the RGB diagnostic sequence and identify the network test as Wi-Fi.
    - Finalize an active CAN capture before a controlled software reset.
    - Keep tests bounded and prevent SD diagnostics from interfering with CAN capture.

  V08c purpose (retained in V08e):
    - Cache immutable device/build information at startup; remove expensive
      device-information queries from recurring status requests.
    - Cache SD card/filesystem metadata on mount and after SD mutations or
      capture finalization rather than refreshing it on every status request.
    - Add a bounded, versioned RAM diagnostic recorder independent of browser navigation.
    - Record periodic subsystem samples and significant diagnostic events.
    - Provide serial and browser controls, status, and CSV export.
    - Make the loop timing event threshold configurable.
    - Preserve the V07 CAN acquisition and binary capture architecture.

  V07 foundation:
    - Preserve the V05 Wi-Fi, SD, HTTP, and diagnostic foundation.
    - Distinguish Wi-Fi CONNECTING from an actual disconnected fault.
    - Drive the onboard WS2812-compatible RGB LED on GPIO4 using the
      Arduino-ESP32 RGB LED/RMT support.
    - Provide a subtle 10-second healthy heartbeat and subsystem fault codes.
    - Maintain bounded fault-event history and a bounded SD-write queue.
    - Append fault and recovery events to /diag/FAULTS.CSV.
    - Initialize native ESP32 TWAI at 250 kbit/s in listen-only mode.
    - Receive CAN frames in a dedicated high-priority FreeRTOS task.
    - Timestamp frames, count traffic, retain a bounded recent-frame history,
      and expose TWAI queue/error instrumentation.
    - Provide controlled software reset and read-only SD file inspection.

  SD pin assignments:
    CS   = GPIO13
    SCK  = GPIO14
    MOSI = GPIO15
    MISO = GPIO2

  CAN pin assignments:
    RX = GPIO26
    TX = GPIO27

  Serial commands (115200 baud):
    help
    status
    events
    faults
    faults clear
    httperrors
    loopevents
    checkpoints
    diag list|status
    diag run <test>
    diag confirm pass|fail
    verbose status|on|off|freeze|resume|clear
    verbose interval <ms>
    diag capture
    diag threshold [ms]
    sdtest
    sd remount
    reset
    ls [path]
    cat <path>
    head <path> [lines]
    tail <path> [lines]
    wifi status
    web status|restart
    mdns status|restart
    wifi connect [SSID|PASSWORD]
    wifi scan
    wifi disconnect
    wifi forget

  Wi-Fi:
    AP SSID: SD-CANbus-Logger
    AP password: CANlogger01
    AP address: 192.168.4.1
    mDNS: http://sd-canbus-logger.local/
    Infrastructure credentials are entered over USB serial and saved in NVS.

  Credential command syntax:
    wifi connect
    Reconnect using the saved infrastructure credentials.
    wifi connect MyNetwork|MyPassword
    The pipe character separates SSID and password and cannot be part of either.
    SSID must be 1-32 characters; password must be 8-63 characters, or empty
    for an open network. Passwords are never printed in diagnostics.

  Browser endpoints:
    /                 Dashboard
    /api/status       System diagnostic snapshot
    /api/can-frames   Recent CAN frame history
    /api/logging      CAN logging status
    /api/logging/start Start a CAN capture
    /api/logging/stop  Stop and finalize a CAN capture
    /api/events       Recent diagnostic events
    /api/http-errors  Recent HTTP 4xx/5xx requests
    /api/loop-events  Recent loop timing anomalies
    /api/diagnostics  Hardware diagnostic test results
    /api/diagnostics/status  Hardware diagnostic test results (explicit status route)
    /api/diagnostics/run  Start a hardware diagnostic (POST test=<id>)
    /api/diagnostics/confirm Confirm LED visual test (POST result=pass|fail)
    /api/diag-capture POST request diagnostic snapshot to SD
    /api/diag-capture/status Diagnostic snapshot capture status
    /api/verbose      Verbose recorder status and controls
    /download-verbose Download RAM diagnostic records as CSV
    /api/faults       Active faults and recent fault/recovery events
    /api/files         List files in an approved SD directory
    /api/file          View an SD file as text
    /download          Download an SD file (cooperative 4 KiB chunks)
    /api/reset         Request a controlled software restart
    /api/test         Run SD write/append/readback verification
    /api/client-error Browser-side fetch error telemetry

  Notes:
    - Remove the microSD card while flashing if required by the board.
    - Select the appropriate ESP32 Dev Module board definition.
    - CAN/TWAI starts at 250 kbit/s in listen-only mode. A dedicated task drains
      the driver RX queue and stores a bounded in-RAM frame history.
    - The CAN logger writes received frames to versioned binary files using a bounded
      FreeRTOS queue; the CAN receive task never performs SD operations.
    - GPIO4 drives the onboard WS2812-compatible addressable RGB LED.
*/

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <FS.h>
#include <SD.h>
#include <SPI.h>
#include <Preferences.h>
#include <ESPmDNS.h>
#include <esp_system.h>
#include <esp_heap_caps.h>
#include <esp_timer.h>
#include <esp32-hal-rgb-led.h>
#include <driver/twai.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

// -----------------------------------------------------------------------------
// Firmware identity and project configuration
// -----------------------------------------------------------------------------

static const char PROJECT_NAME[] = "SD-CANbus-Logger";
static const char FIRMWARE_VERSION[] = "V23";
static const char BUILD_LABEL[] = __DATE__ " " __TIME__;

static const char WIFI_AP_SSID[] = "SD-CANbus-Logger";
static const char WIFI_AP_PASSWORD[] = "CANlogger01";
static const char MDNS_HOSTNAME[] = "sd-canbus-logger";

static const uint32_t WIFI_CONNECT_TIMEOUT_MS = 20000;
static const uint32_t WIFI_RETRY_INTERVAL_MS = 30000;
static const uint32_t MDNS_RETRY_INTERVAL_MS = 10000;

// -----------------------------------------------------------------------------
// Hardware pin assignments
// -----------------------------------------------------------------------------

static const int SD_CS_PIN   = 13;
static const int SD_SCK_PIN  = 14;
static const int SD_MOSI_PIN = 15;
static const int SD_MISO_PIN = 2;

static const int CAN_RX_PIN = 26;
static const int CAN_TX_PIN = 27;
static const uint32_t CAN_BITRATE = 250000;
volatile uint32_t canCurrentBitrate = CAN_BITRATE;
static const uint16_t CAN_RX_DRIVER_QUEUE_LENGTH = 64;
static const uint8_t CAN_FRAME_HISTORY_SIZE = 32;
static const uint16_t CAN_LOG_QUEUE_LENGTH = 512;
static const uint8_t CAN_LOG_BATCH_RECORDS = 32;
static const uint16_t CAN_LOG_FORMAT_VERSION = 2;
static const uint16_t CAN_RX_TASK_STACK_BYTES = 4096;
static const UBaseType_t CAN_RX_TASK_PRIORITY = 3;
static const BaseType_t CAN_RX_TASK_CORE = 1;

// Onboard addressable RGB LED: GPIO4 is the WS2812 data input.
static const int RGB_LED_DATA_PIN = 4;
static const uint32_t LED_HEARTBEAT_INTERVAL_MS = 10000;
static const uint16_t LED_HEARTBEAT_PULSE_MS = 25;

static const uint32_t SD_SPI_FREQUENCY = 4000000;
static const char SD_TEST_DIRECTORY[] = "/diag";
static const char SD_TEST_FILE[] = "/diag/SDTEST.TXT";
static const char FAULT_LOG_FILE[] = "/diag/FAULTS.CSV";

// -----------------------------------------------------------------------------
// Diagnostic data model
// -----------------------------------------------------------------------------

static const uint8_t EVENT_HISTORY_SIZE = 32;
static const uint8_t MAX_BOOT_CHECKPOINTS = 12;
static const uint8_t HTTP_ERROR_HISTORY_SIZE = 8;
static const uint8_t LOOP_EVENT_HISTORY_SIZE = 8;
static uint32_t loopDiagnosticThresholdMs = 100; // Default 100 ms; configurable 10-1000 ms

struct DiagnosticEvent {
  uint32_t uptimeMs;
  char severity[6];
  char message[64];
};

struct BootCheckpoint {
  char name[24];
  uint32_t freeHeap;
  uint32_t minimumHeap;
  uint32_t largestBlock;
  uint32_t internalFree;
};

struct HttpErrorRecord {
  uint32_t uptimeMs;
  uint16_t statusCode;
  char method[8];
  char uri[72];
};

struct LoopTimingRecord {
  uint32_t uptimeMs;
  uint32_t gapUs;
  uint32_t durationUs;
  uint16_t relatedHttpStatus;
  char relatedHttpRoute[48];
};

struct CanFrameRecord {
  uint64_t timestampUs;       // esp_timer_get_time(): microseconds since boot.
  uint32_t identifier;
  uint8_t dataLengthCode;
  uint8_t data[8];
  bool extended;
  bool remote;
  bool transmitted;
  bool selfReceived;
};

// On-card binary format. All fields are written in the ESP32's little-endian
// representation. Header and record sizes are fixed and versioned.
#pragma pack(push, 1)
struct CanLogFileHeader {
  char magic[4];              // "SCNL"
  uint16_t formatVersion;
  uint16_t headerSize;
  uint16_t recordSize;
  uint16_t reserved;
  uint32_t bitrate;
  uint32_t bootId;
  uint64_t startTimestampUs;
  uint32_t reserved2;
};
struct CanLogRecord {
  uint64_t timestampUs;
  uint32_t identifier;
  uint8_t flags;              // bit 0 extended, bit 1 remote, bit 2 TX (V2)
  uint8_t dlc;
  uint8_t data[8];
};
#pragma pack(pop)
static_assert(sizeof(CanLogFileHeader) == 32, "CAN log header size changed");
static_assert(sizeof(CanLogRecord) == 22, "CAN log record size changed");
// User-selectable per-file rotation threshold. Capacity is derived from the
// binary format; valid settings are 1-64 MiB. Default is 8 MiB.
static const uint8_t CAN_LOG_MIN_FILE_SIZE_MIB = 1;
static const uint8_t CAN_LOG_MAX_FILE_SIZE_MIB = 64;
static const uint8_t CAN_LOG_DEFAULT_FILE_SIZE_MIB = 8;
static const uint32_t CAN_LOG_MAX_DOWNLOAD_BYTES = 64UL * 1024UL * 1024UL;

// Fault IDs represent independent fault conditions. Several conditions can be
// active simultaneously within the same subsystem.
enum FaultId : uint8_t {
  FAULT_WIFI_AP = 0,
  FAULT_WIFI_STA,
  FAULT_SD_MOUNT,
  FAULT_SD_TEST,
  FAULT_SD_LOG,
  FAULT_CAN_DRIVER,
  FAULT_ID_COUNT
};

struct ActiveFault {
  bool active;
  uint16_t code;
  char subsystem[8];
  char description[72];
};

struct FaultEventRecord {
  uint64_t timestampUs;
  uint32_t bootId;
  uint32_t sequence;
  uint16_t code;
  char subsystem[8];
  char event[20];
  char description[72];
};

static const uint8_t FAULT_EVENT_QUEUE_SIZE = 16;
static const uint8_t FAULT_HISTORY_SIZE = 16;
static const uint32_t FAULT_LOG_RETRY_INTERVAL_MS = 10000;

ActiveFault activeFaults[FAULT_ID_COUNT];
FaultEventRecord faultEventQueue[FAULT_EVENT_QUEUE_SIZE];
uint8_t faultQueueHead = 0;
uint8_t faultQueueTail = 0;
uint8_t faultQueueCount = 0;
uint32_t faultQueueDropCount = 0;

FaultEventRecord faultEventHistory[FAULT_HISTORY_SIZE];
uint8_t faultHistoryHead = 0;
uint8_t faultHistoryCount = 0;

uint32_t faultBootId = 0;
uint32_t faultEventSequence = 0;
bool faultBootIdPersistent = false;
bool faultLogReady = false;
uint32_t faultLogWriteCount = 0;
uint32_t faultLogWriteFailures = 0;
uint32_t nextFaultLogRetryMs = 0;

// LED patterns are advanced by updateLed() without delay().
enum LedPattern : uint8_t {
  LED_PATTERN_STARTUP = 0,
  LED_PATTERN_IDLE,
  LED_PATTERN_HEARTBEAT,
  LED_PATTERN_TRANSITION,
  LED_PATTERN_FAULT
};

LedPattern ledPattern = LED_PATTERN_STARTUP;
bool ledInitialized = false;
bool ledTransitionPending = false;
uint8_t ledStartupStep = 0;
uint8_t ledFaultSubsystem = 0;
uint8_t ledFaultFlashesRemaining = 0;
bool ledFaultGap = false;
uint32_t ledNextActionMs = 0;
uint32_t ledLastHeartbeatMs = 0;

DiagnosticEvent eventHistory[EVENT_HISTORY_SIZE];
uint8_t eventHead = 0;   // Next position to write.
uint8_t eventCount = 0;

BootCheckpoint bootCheckpoints[MAX_BOOT_CHECKPOINTS];
uint8_t bootCheckpointCount = 0;

HttpErrorRecord httpErrorHistory[HTTP_ERROR_HISTORY_SIZE];
uint8_t httpErrorHead = 0;
uint8_t httpErrorCount = 0;

LoopTimingRecord loopEventHistory[LOOP_EVENT_HISTORY_SIZE];
uint8_t loopEventHead = 0;
uint8_t loopEventCount = 0;
uint32_t loopTimingEventCount = 0;

// -----------------------------------------------------------------------------
// V08e cached system information and V08c verbose diagnostic recorder
// -----------------------------------------------------------------------------

static const uint16_t DIAG_RECORD_CAPACITY = 512;
static const uint16_t DIAG_RECORD_FORMAT_VERSION = 1;
static const uint32_t DIAG_DEFAULT_SAMPLE_INTERVAL_MS = 1000;
static const uint32_t DIAG_SLOW_SAMPLE_INTERVAL_MS = 5000;
static const uint32_t DIAG_MIN_SAMPLE_INTERVAL_MS = 250;
static const uint32_t DIAG_MAX_SAMPLE_INTERVAL_MS = 10000;
static const uint32_t DIAG_MIN_LOOP_THRESHOLD_MS = 10;
static const uint32_t DIAG_MAX_LOOP_THRESHOLD_MS = 1000;

enum DiagnosticRecordType : uint8_t {
  DIAG_TYPE_U32 = 1,
  DIAG_TYPE_I32 = 2,
  DIAG_TYPE_BOOL = 3,
  DIAG_TYPE_EVENT = 4
};

enum DiagnosticRecordId : uint16_t {
  DIAG_ID_BOOT = 1,
  DIAG_ID_EVENT_HASH,
  DIAG_ID_FAULT_STATE,
  DIAG_ID_LOOP_GAP_US,
  DIAG_ID_LOOP_DURATION_US,
  DIAG_ID_HTTP_HANDLER_US,
  DIAG_ID_HTTP_ROUTE_HASH,
  DIAG_ID_HEAP_FREE_BYTES,
  DIAG_ID_HEAP_LARGEST_BYTES,
  DIAG_ID_LOOP_LAST_GAP_US,
  DIAG_ID_LOOP_LAST_DURATION_US,
  DIAG_ID_WIFI_RSSI_DBM,
  DIAG_ID_CAN_FRAMES_RECEIVED,
  DIAG_ID_CAN_RECEIVE_ERRORS,
  DIAG_ID_CAN_RX_QUEUE_DEPTH,
  DIAG_ID_CAN_LOG_QUEUE_DEPTH,
  DIAG_ID_CAN_LOG_QUEUE_DROPS,
  DIAG_ID_SD_WRITE_FAILURES,
  DIAG_ID_SD_READ_FAILURES,
  DIAG_ID_SD_WRITE_DURATION_MS,
  DIAG_ID_SD_READ_DURATION_MS,
  DIAG_ID_CAN_LOG_WRITE_MS,
  DIAG_ID_CAN_LOG_BATCH_RECORDS,
  DIAG_ID_ACTIVE_FAULT_COUNT,
  DIAG_ID_HEAP_MIN_FREE_BYTES,
  DIAG_ID_HEAP_INTERNAL_FREE_BYTES,
  DIAG_ID_WIFI_AP_CLIENTS,
  DIAG_ID_WIFI_STA_STATE,
  DIAG_ID_WIFI_DISCONNECTS,
  DIAG_ID_SD_MOUNTED,
  DIAG_ID_SD_MOUNT_FAILURES,
  DIAG_ID_SD_WRITE_OPERATIONS,
  DIAG_ID_SD_READ_OPERATIONS,
  DIAG_ID_SD_LAST_WRITE_MS,
  DIAG_ID_SD_LAST_READ_MS,
  DIAG_ID_HTTP_REQUESTS,
  DIAG_ID_HTTP_ERRORS,
  DIAG_ID_HTTP_CLIENT_ERRORS,
  DIAG_ID_LOOP_ITERATIONS,
  DIAG_ID_LOOP_MAX_DURATION_US,
  DIAG_ID_LOOP_MAX_GAP_US,
  DIAG_ID_CAN_BUS_OFF_COUNT,
  DIAG_ID_CAN_RECOVERY_COUNT,
  DIAG_ID_CAN_BUS_ERRORS,
  DIAG_ID_CAN_DRIVER_MISSED,
  DIAG_ID_CAN_LOG_STATE,
  DIAG_ID_CAN_LOG_FRAMES_WRITTEN,
  DIAG_ID_CAN_LOG_WRITE_FAILURES,
  DIAG_ID_CAN_LOG_LAST_WRITE_MS,
  DIAG_ID_FAULT_QUEUE_DROPS,
  DIAG_ID_STATUS_SD_REFRESH_US,
  DIAG_ID_STATUS_SD_CARD_TYPE_US,
  DIAG_ID_STATUS_SD_CARD_SIZE_US,
  DIAG_ID_STATUS_SD_TOTAL_BYTES_US,
  DIAG_ID_STATUS_SD_USED_BYTES_US,
  DIAG_ID_STATUS_SYSTEM_MEMORY_US,
  DIAG_ID_STATUS_WIFI_US,
  DIAG_ID_STATUS_SD_JSON_US,
  DIAG_ID_STATUS_HTTP_LOOP_FAULT_US,
  DIAG_ID_STATUS_CAN_SNAPSHOT_US,
  DIAG_ID_STATUS_CAN_JSON_US,
  DIAG_ID_STATUS_JSON_TOTAL_US,
  DIAG_ID_STATUS_RESPONSE_SEND_US,
  DIAG_ID_STATUS_SYS_HEAP_US,
  DIAG_ID_STATUS_SYS_DEVICE_US,
  DIAG_ID_STATUS_SYS_RUNTIME_US,
  DIAG_ID_STATUS_SYS_HEALTH_US,
  DIAG_ID_STATUS_SYS_HEALTH_DETAILS_US,
  DIAG_ID_STATUS_SYS_OTHER_US,
  DIAG_ID_STATUS_SYS_CHIP_MODEL_US,
  DIAG_ID_STATUS_SYS_CHIP_REVISION_US,
  DIAG_ID_STATUS_SYS_CPU_FREQ_US,
  DIAG_ID_STATUS_SYS_FLASH_SIZE_US,
  DIAG_ID_STATUS_SYS_SKETCH_SIZE_US,
  DIAG_ID_STATUS_SYS_FREE_SKETCH_US,
  DIAG_ID_MDNS_STARTED,
  DIAG_ID_MDNS_INTERFACE_MASK,
  DIAG_ID_MDNS_START_ATTEMPTS,
  DIAG_ID_MDNS_START_FAILURES,
  DIAG_ID_MDNS_SERVICE_ADD_FAILURES,
  DIAG_ID_MDNS_INTERFACE_CHANGES,
  DIAG_ID_MDNS_LIFECYCLE_EVENTS,
  DIAG_ID_ROOT_HTML_BUILD_US,
  DIAG_ID_ROOT_RESPONSE_SEND_US,
  DIAG_ID_ROOT_BODY_BYTES,
  DIAG_ID_ROOT_HEADER_WRITE_US,
  DIAG_ID_ROOT_HEADER_BYTES_REQUESTED,
  DIAG_ID_ROOT_HEADER_BYTES_ACCEPTED,
  DIAG_ID_ROOT_BODY_WRITE_US,
  DIAG_ID_ROOT_BODY_BYTES_REQUESTED,
  DIAG_ID_ROOT_BODY_BYTES_ACCEPTED,
  DIAG_ID_ROOT_WRITE_CALLS
};

#pragma pack(push, 1)
struct DiagnosticRecord {
  uint64_t timestampUs;
  uint16_t recordId;
  uint8_t dataType;
  uint8_t flags;
  uint32_t value;
  uint32_t context;
};
#pragma pack(pop)
static_assert(sizeof(DiagnosticRecord) == 20, "Diagnostic record size changed");

DiagnosticRecord diagnosticRecords[DIAG_RECORD_CAPACITY];
uint16_t diagnosticRecordHead = 0;
uint16_t diagnosticRecordCount = 0;
uint32_t diagnosticRecordsTotal = 0;
uint32_t diagnosticRecordsOverwritten = 0;
uint32_t diagnosticClearCount = 0;
uint32_t diagnosticSampleIntervalMs = DIAG_DEFAULT_SAMPLE_INTERVAL_MS;
uint32_t diagnosticLastSampleMs = 0;
uint32_t diagnosticLastSlowSampleMs = 0;
uint32_t diagnosticLastRecordCostUs = 0;
uint32_t diagnosticMaxRecordCostUs = 0;
uint32_t diagnosticLastSampleCostUs = 0;
uint32_t diagnosticMaxSampleCostUs = 0;
bool verboseLoggingEnabled = false;
bool verboseLoggingFrozen = false;
portMUX_TYPE diagnosticMux = portMUX_INITIALIZER_UNLOCKED;

// V11 always-on event history and bounded SD diagnostic capture.
static const uint8_t ALWAYS_EVENT_CAPACITY = 64;
static const uint32_t DIAG_CAPTURE_COOLDOWN_MS = 60000;
static const uint8_t DIAG_CAPTURE_RECORDS_PER_LOOP = 8;
struct AlwaysDiagnosticEvent {
  uint64_t timestampUs;
  uint16_t code;
  uint8_t severity;
  uint32_t value;
  uint32_t context;
  char message[48];
};
AlwaysDiagnosticEvent alwaysEvents[ALWAYS_EVENT_CAPACITY];
uint8_t alwaysEventHead = 0;
uint8_t alwaysEventCount = 0;
uint32_t alwaysEventOverwrites = 0;
uint32_t diagnosticCaptureSequence = 0;
uint32_t diagnosticCaptureRequests = 0;
uint32_t diagnosticCaptureCompleted = 0;
uint32_t diagnosticCaptureFailures = 0;
uint32_t diagnosticCaptureCoalesced = 0;
uint32_t diagnosticCaptureLastMs = 0;
uint32_t diagnosticCaptureLastDurationMs = 0;
uint32_t diagnosticCaptureLastRecords = 0;
uint32_t diagnosticCaptureLastEvents = 0;
uint32_t diagnosticCaptureLastTriggers = 0;
uint32_t diagnosticCapturePendingTriggers = 0;
uint32_t diagnosticCaptureLastDropCount = 0;
uint32_t diagnosticCaptureLastSdWriteFailures = 0;
uint32_t diagnosticCaptureLastSdReadFailures = 0;
uint32_t diagnosticCaptureLastSdMountFailures = 0;
bool diagnosticCapturePending = false;
bool diagnosticCaptureWriting = false;
bool diagnosticCaptureAutomatic = false;
char diagnosticCaptureReason[64] = "none";
char diagnosticCapturePath[40] = "";
File diagnosticCaptureFile;
AlwaysDiagnosticEvent diagnosticCaptureEventSnapshot[ALWAYS_EVENT_CAPACITY];
uint8_t diagnosticCaptureEventSnapshotCount = 0;
DiagnosticRecord diagnosticCaptureRecordSnapshot[DIAG_RECORD_CAPACITY];
uint16_t diagnosticCaptureRecordSnapshotCount = 0;
uint16_t diagnosticCaptureEventIndex = 0;
uint16_t diagnosticCaptureRecordIndex = 0;
uint32_t diagnosticCaptureStartedMs = 0;
String diagnosticCaptureSummary;


// -----------------------------------------------------------------------------
// V10 hardware diagnostic test framework
// -----------------------------------------------------------------------------

enum DiagnosticTestId : int8_t {
  DIAG_TEST_LED = 0,
  DIAG_TEST_SD,
  DIAG_TEST_CAN,
  DIAG_TEST_WIFI,
  DIAG_TEST_COUNT
};

struct DiagnosticTestResult {
  const char *id;
  const char *name;
  char state[24];       // NOT TESTED, RUNNING, AWAITING_CONFIRMATION, COMPLETE
  char result[16];      // NOT TESTED, PASS, WARN, FAIL
  char detail[112];
  uint32_t lastRunMs;
  uint32_t durationMs;
};

DiagnosticTestResult diagnosticTests[DIAG_TEST_COUNT] = {
  {"led", "LED RGB visual check", "NOT TESTED", "NOT TESTED", "Not run", 0, 0},
  {"sd", "SD write/readback", "NOT TESTED", "NOT TESTED", "Not run", 0, 0},
  {"can", "CAN activity", "NOT TESTED", "NOT TESTED", "Not run", 0, 0},
  {"wifi", "Wi-Fi AP/STA status", "NOT TESTED", "NOT TESTED", "Not run", 0, 0}
};

int8_t diagnosticTestActive = -1;
uint32_t diagnosticTestStartedMs = 0;
uint32_t diagnosticCanStartFrames = 0;
uint32_t diagnosticCanStartMs = 0;
bool diagnosticLedActive = false;
bool diagnosticLedAwaitingConfirmation = false;
uint8_t diagnosticLedPhase = 0; // 0-17: three pulses each for red, green, blue
uint32_t diagnosticLedNextMs = 0;
static const uint32_t DIAGNOSTIC_LED_PHASE_MS = 100;

// -----------------------------------------------------------------------------
// Runtime objects
// -----------------------------------------------------------------------------

// WebServer ignores the return values from its header/body socket writes.
// Intercept only GET / so diagnostics can compare requested bytes with bytes
// accepted by NetworkClient without changing the framework write behavior.
class InstrumentedWebServer : public WebServer {
public:
  using WebServer::WebServer;

  void beginRootResponseTrace() {
    rootTraceActive = true;
    rootWriteIndex = 0;
    rootWriteCalls = 0;
    rootHeaderRequested = rootHeaderAccepted = rootHeaderDurationUs = 0;
    rootBodyRequested = rootBodyAccepted = rootBodyDurationUs = 0;
  }

  void endRootResponseTrace() { rootTraceActive = false; }
  uint32_t rootHeaderRequestedBytes() const { return rootHeaderRequested; }
  uint32_t rootHeaderAcceptedBytes() const { return rootHeaderAccepted; }
  uint32_t rootHeaderWriteDurationUs() const { return rootHeaderDurationUs; }
  uint32_t rootBodyRequestedBytes() const { return rootBodyRequested; }
  uint32_t rootBodyAcceptedBytes() const { return rootBodyAccepted; }
  uint32_t rootBodyWriteDurationUs() const { return rootBodyDurationUs; }
  uint32_t rootWriteCallCount() const { return rootWriteCalls; }

protected:
  size_t _currentClientWrite(const char *buffer, size_t length) override {
    if (!rootTraceActive) return WebServer::_currentClientWrite(buffer, length);

    uint32_t startedUs = micros();
    size_t accepted = WebServer::_currentClientWrite(buffer, length);
    uint32_t durationUs = micros() - startedUs;
    recordRootWrite(length, accepted, durationUs);
    return accepted;
  }

  size_t _currentClientWrite_P(PGM_P buffer, size_t length) override {
    if (!rootTraceActive) return WebServer::_currentClientWrite_P(buffer, length);

    uint32_t startedUs = micros();
    size_t accepted = WebServer::_currentClientWrite_P(buffer, length);
    uint32_t durationUs = micros() - startedUs;
    recordRootWrite(length, accepted, durationUs);
    return accepted;
  }

private:
  void recordRootWrite(size_t requested, size_t accepted, uint32_t durationUs) {
    if (rootWriteIndex == 0) {
      rootHeaderRequested = requested;
      rootHeaderAccepted = accepted;
      rootHeaderDurationUs = durationUs;
    } else {
      rootBodyRequested += requested;
      rootBodyAccepted += accepted;
      rootBodyDurationUs += durationUs;
    }
    rootWriteIndex++;
    rootWriteCalls++;
  }

  bool rootTraceActive = false;
  uint8_t rootWriteIndex = 0;
  uint32_t rootWriteCalls = 0;
  uint32_t rootHeaderRequested = 0;
  uint32_t rootHeaderAccepted = 0;
  uint32_t rootHeaderDurationUs = 0;
  uint32_t rootBodyRequested = 0;
  uint32_t rootBodyAccepted = 0;
  uint32_t rootBodyDurationUs = 0;
};

InstrumentedWebServer server(80);
Preferences preferences;
Preferences diagnosticPreferences;

// Wi-Fi callbacks run outside loop(); defer persistent diagnostic writes to loop().
struct WiFiEventDiagnosticRecord {
  int32_t eventId;
  uint32_t uptimeMs;
  int32_t disconnectReason;
};
static const uint8_t WIFI_EVENT_DIAGNOSTIC_QUEUE_LENGTH = 16;
QueueHandle_t wifiEventDiagnosticQueue = nullptr;
volatile uint32_t wifiEventDiagnosticAccepted = 0;
volatile uint32_t wifiEventDiagnosticDrops = 0;
uint32_t wifiEventDiagnosticProcessed = 0;
int32_t wifiEventDiagnosticLastId = -1;
uint32_t wifiEventDiagnosticLastUptimeMs = 0;
char wifiEventDiagnosticLastName[24] = "none";

bool preferencesReady = false;
bool diagnosticPreferencesReady = false;
bool wifiApStarted = false;
bool wifiStaConnected = false;
bool wifiStaWasConnected = false;
bool wifiStaConnecting = false;
bool wifiStaManuallyDisconnected = false;
bool mdnsStarted = false;
bool wifiScanInProgress = false;
bool webServerStarted = false;
bool webTransferActive = false;
char webTransferName[32] = "none";
uint32_t webTransferStartedMs = 0;
uint32_t webTransferStartedUs = 0;
uint32_t webTransferDurationCurrentLoopUs = 0;
uint32_t webTransferDurationPreviousLoopUs = 0;
uint32_t webTransferCount = 0;
uint32_t webTransferFailures = 0;
uint32_t webTransferLastDurationMs = 0;
uint32_t webServerRestartCount = 0;
uint32_t mdnsStartAttempts = 0;
uint32_t mdnsStartSuccesses = 0;
uint32_t mdnsStartFailures = 0;
uint32_t mdnsRestartCount = 0;
int8_t mdnsLastInterfaceMask = -1;
char mdnsLastResult[64] = "not attempted";
char mdnsLastRestartReason[48] = "none; automatic interface restart disabled";
uint32_t mdnsLastSuccessMs = 0;
uint32_t mdnsServiceAddFailures = 0;
uint32_t mdnsInterfaceChangeCount = 0;
uint32_t mdnsLifecycleEventCount = 0;
uint32_t mdnsLastEventMs = 0;
uint32_t mdnsLastServiceAddMs = 0;
uint32_t mdnsLastInterfaceChangeMs = 0;
int8_t mdnsLastStartInterfaceMask = -1;
bool mdnsHttpServiceAdded = false;
char mdnsLastEvent[32] = "none";
char mdnsLastEventDetail[80] = "No mDNS lifecycle event recorded";
char mdnsLastStartApIp[16] = "0.0.0.0";
char mdnsObservedApIp[16] = "0.0.0.0";
char mdnsObservedStaIp[16] = "0.0.0.0";
char mdnsLastStartStaIp[16] = "0.0.0.0";

// The public Arduino-ESP32 MDNSResponder API does not expose callbacks or
// counters for inbound questions or outbound responder answers. Keep these
// explicitly unavailable; zero would incorrectly imply that none occurred.
static const bool MDNS_QUERY_RX_INSTRUMENTED = false;
static const bool MDNS_RESPONSE_TX_INSTRUMENTED = false;
static const bool MDNS_RUNTIME_RESOLUTION_VERIFIED = false;
#if defined(CONFIG_MDNS_PREDEF_NETIF_STA) && CONFIG_MDNS_PREDEF_NETIF_STA
static const bool MDNS_STA_NETIF_ENABLED = true;
#else
static const bool MDNS_STA_NETIF_ENABLED = false;
#endif
#if defined(CONFIG_MDNS_PREDEF_NETIF_AP) && CONFIG_MDNS_PREDEF_NETIF_AP
static const bool MDNS_AP_NETIF_ENABLED = true;
#else
static const bool MDNS_AP_NETIF_ENABLED = false;
#endif


// Commands received during a synchronous HTTP transfer are acknowledged and
// retained in a bounded FIFO. They execute after the transfer releases its
// SD/network resource locks.
static const uint8_t SERIAL_DEFERRED_QUEUE_LENGTH = 8;
char serialDeferredQueue[SERIAL_DEFERRED_QUEUE_LENGTH][160];
uint8_t serialDeferredHead = 0;
uint8_t serialDeferredTail = 0;
uint8_t serialDeferredCount = 0;
uint32_t serialDeferredAccepted = 0;
uint32_t serialDeferredRejected = 0;
uint32_t serialDeferredExecuted = 0;

bool sdReady = false;
bool sdTestPassed = false;
bool sdTestRunning = false;
bool sdOperationActive = false;
uint32_t sdFileListRequests = 0;
uint32_t sdFileReadRequests = 0;
uint32_t sdFileDownloadRequests = 0;
uint32_t sdFileOperationFailures = 0;

bool canDriverInstalled = false;
bool canInitialized = false;
QueueHandle_t canLogQueue = nullptr;
File canLogFile;
volatile bool canLoggingActive = false;
uint32_t canLogEnqueueInFlight = 0; // Protected by canMux.
bool canLoggingStopping = false;
bool canLogRotating = false;
bool canLogFileOpen = false;
char canLogCurrentPath[40] = "";
uint32_t canLogFileSequence = 0;
uint32_t canLogFilesCreated = 0;
uint32_t canLogFramesQueued = 0;
uint32_t canLogFramesWritten = 0;
uint32_t canLogQueueDrops = 0;
uint32_t canLogWriteFailures = 0;
uint32_t canLogWriteOperations = 0;
uint32_t canLogLastWriteMs = 0;
uint32_t canLogMaxWriteMs = 0;
uint32_t canLogLastBatchRecords = 0;
uint32_t canLogQueueHighWater = 0;
uint32_t canLogStartTimestampUs = 0;
uint32_t canLogMaxFileSizeBytes = CAN_LOG_DEFAULT_FILE_SIZE_MIB * 1024UL * 1024UL;
uint32_t canLogCurrentFileRecords = 0;
uint32_t canLogRotationCount = 0;
uint32_t canLogLastFlushMs = 0;
bool canRecoveryRequested = false;
bool canRxTaskStarted = false;
bool canRxTaskRunning = false;
volatile bool canRxPauseRequested = false;
volatile bool canRxPaused = false;
bool canReconfiguring = false;

// V18 transmit controller. The TWAI driver is installed in listen-only mode
// until an operator explicitly starts TX. Mode changes are performed by the
// loop task after the RX task acknowledges a pause.
bool canTxActive = false;
bool canTxCyclic = false;
bool canTxSelfReception = false;
bool canTxNoAck = false;
bool canTxModeConfigured = false;
bool canTxConfiguredNoAck = false;
bool canTxPending = false;
uint32_t canTxPendingSinceMs = 0;
bool canTxStopRequested = false;
bool canTxFailureLatched = false;
bool canTxModeChangePending = false;
uint32_t canTxIdentifier = 0;
uint8_t canTxDlc = 8;
uint8_t canTxData[8] = {0};
bool canTxExtended = false;
uint32_t canTxRateHz = 10;
uint32_t canTxIntervalUs = 100000;
uint64_t canTxNextDueUs = 0;
uint32_t canTxSubmitted = 0;
uint32_t canTxSucceeded = 0;
uint32_t canTxFailed = 0;
uint32_t canTxBusy = 0;
uint32_t canTxLastError = 0;
uint64_t canTxLastSuccessUs = 0;
uint32_t canTxLastDurationUs = 0;
uint32_t canTxModeChanges = 0;
char canTxState[24] = "DISABLED";

TaskHandle_t canRxTaskHandle = nullptr;
String canStateText = "NOT INITIALIZED";
uint32_t canInitAttempts = 0;
uint32_t canInitFailures = 0;
uint32_t canBusOffCount = 0;
bool canBusOffLatched = false;
uint32_t canRecoveryCount = 0;
uint32_t canRecoveryAttempts = 0;
uint32_t canRxQueueFullCount = 0;
uint32_t canReceiveErrors = 0;
uint32_t canFramesReceived = 0;
uint32_t canFramesTransmitted = 0;
uint32_t canSelfReceivedCount = 0;
volatile bool canTxEchoPending = false;
uint64_t canTxEchoTimestampUs = 0;
uint32_t canTxEchoIdentifier = 0;
uint8_t canTxEchoDlc = 0;
uint8_t canTxEchoData[8] = {0};
bool canTxEchoExtended = false;
uint32_t canStandardFrames = 0;
uint32_t canExtendedFrames = 0;
uint32_t canRemoteFrames = 0;
uint32_t canHistoryOverwrites = 0;
uint32_t canDriverRxQueueDepth = 0;
uint32_t canDriverRxQueueMaxDepth = 0;
uint32_t canDriverRxMissedCount = 0;
uint32_t canDriverRxOverrunCount = 0;
uint32_t canDriverRxErrorCounter = 0;
uint32_t canDriverTxErrorCounter = 0;
uint32_t canDriverBusErrorCount = 0;
uint32_t canDriverArbitrationLostCount = 0;
uint32_t canDriverTxFailedCount = 0;
uint64_t canLastFrameTimestampUs = 0;
uint32_t canLastError = 0;
uint32_t canLastStatePollMs = 0;
CanFrameRecord canFrameHistory[CAN_FRAME_HISTORY_SIZE];
uint8_t canFrameHistoryHead = 0;
uint8_t canFrameHistoryCount = 0;
portMUX_TYPE canMux = portMUX_INITIALIZER_UNLOCKED;

// OBD-II session state. All CAN reads continue through canReceiveTask; the
// web loop advances requests and parses bounded response frames.
struct ObdPidValue { uint8_t pid; uint8_t length; uint8_t bytes[4]; bool valid; };
static const uint8_t OBD_PID_VALUE_COUNT = 32;
ObdPidValue obdPidValues[OBD_PID_VALUE_COUNT] = {};
QueueHandle_t obdRxQueue = nullptr;
volatile bool obdEnabled = false, obdPolling = false, obdAutoLogging = false;
volatile bool obdStartRequested = false, obdStopRequested = false;
uint32_t obdPollIntervalMs = 1000, obdNextPollMs = 0;
uint32_t obdBitrate = 0;
char obdState[24] = "OFF";
char obdLastError[96] = "";
uint8_t obdService = 0, obdPid = 0, obdScanGroup = 0;
uint8_t obdResp[64] = {}, obdRespLength = 0, obdRespExpected = 0, obdRespNextSeq = 1;
uint32_t obdResponseId = 0x7E8, obdDeadlineMs = 0;
uint8_t obdDtcMode = 0;
char obdDtcJson[1024] = "[]";
bool obdRequestPending = false, obdFrameComplete = false;
bool obdInitialRead = false;
bool obdSupported[256] = {};
char obdDtcCurrent[640]="[]", obdDtcPending[640]="[]", obdDtcPermanent[640]="[]";

String configuredStaSsid;
String configuredStaPassword;  // Never printed or returned by an endpoint.

String sdLastResult = "Not run";
String sdCardTypeText = "Unknown";
uint64_t sdCardCapacityBytes = 0;
uint64_t sdTotalBytes = 0;
uint64_t sdUsedBytes = 0;

// Immutable or boot-stable system information. Initialized once during setup.
struct SystemInfoCache {
  bool initialized = false;
  String arduinoCoreVersion;
  String espIdfVersion;
  String chipModel;
  String resetReason;
  String apMac;
  String staMac;
  uint32_t chipRevision = 0;
  uint32_t cpuMHz = 0;
  uint32_t flashChipSize = 0;
  uint32_t sketchSize = 0;
  uint32_t freeSketchSpace = 0;
};
SystemInfoCache systemInfo;

uint32_t bootMillis = 0;
uint32_t staAttemptStartedMs = 0;
uint32_t nextStaRetryMs = 0;
uint32_t lastMdnsAttemptMs = 0;
uint32_t staConnectedSinceMs = 0;
uint32_t lastStaConnectionDurationMs = 0;
uint32_t staConnectAttempts = 0;
uint32_t staDisconnectCount = 0;
int lastStaDisconnectReason = -1;

uint32_t sdMountAttempts = 0;
uint32_t sdMountFailures = 0;
uint32_t sdTestCount = 0;
uint32_t sdTestDurationMs = 0;
uint32_t sdWriteOperations = 0;
uint32_t sdWriteFailures = 0;
uint32_t sdReadOperations = 0;
uint32_t sdReadFailures = 0;
uint32_t sdLastWriteDurationMs = 0;
uint32_t sdMaxWriteDurationMs = 0;
uint64_t sdTotalWriteDurationMs = 0;
uint32_t sdLastReadDurationMs = 0;
uint32_t sdMaxReadDurationMs = 0;
uint64_t sdTotalReadDurationMs = 0;

uint32_t httpRequests = 0;
uint32_t httpRootRequests = 0;
uint32_t httpStatusRequests = 0;
uint32_t httpTestRequests = 0;
uint32_t httpEventsRequests = 0;
uint32_t httpClientErrorReports = 0;
uint32_t httpNotFoundRequests = 0;
uint32_t httpErrorResponses = 0;
uint32_t httpLastDurationUs = 0;
uint32_t httpMaxDurationUs = 0;
char httpLastRoute[80] = "none";
uint16_t httpLastStatusCode = 0;
char httpMaxRoute[80] = "none";
uint16_t httpMaxStatusCode = 0;
uint32_t httpRootLastBuildUs = 0;
uint32_t httpRootMaxBuildUs = 0;
uint32_t httpRootLastSendUs = 0;
uint32_t httpRootMaxSendUs = 0;
uint32_t httpRootLastBodyBytes = 0;
uint32_t httpRootMaxBodyBytes = 0;
uint16_t httpRootLastStatusCode = 0;
uint32_t httpRootLastHeaderRequestedBytes = 0;
uint32_t httpRootLastHeaderAcceptedBytes = 0;
uint32_t httpRootLastHeaderWriteUs = 0;
uint32_t httpRootMaxHeaderWriteUs = 0;
uint32_t httpRootLastBodyRequestedBytes = 0;
uint32_t httpRootLastBodyAcceptedBytes = 0;
uint32_t httpRootLastBodyWriteUs = 0;
uint32_t httpRootMaxBodyWriteUs = 0;
uint32_t httpRootLastWriteCalls = 0;

uint32_t loopCount = 0;
uint32_t loopLastDurationUs = 0;
uint32_t loopMaxDurationUs = 0;
uint32_t loopLastGapUs = 0;
uint32_t loopMaxGapUs = 0;
uint32_t loopPreviousStartUs = 0;

char serialCommandBuffer[160];
size_t serialCommandLength = 0;
bool serialCommandOverflow = false;

// Per-request timing breakdown for GET /api/status. Values are microseconds.
struct StatusJsonTimings {
  uint32_t sdRefreshUs = 0;
  uint32_t sdCardTypeUs = 0;
  uint32_t sdCardSizeUs = 0;
  uint32_t sdTotalBytesUs = 0;
  uint32_t sdUsedBytesUs = 0;
  uint32_t systemMemoryUs = 0;
  uint32_t wifiUs = 0;
  uint32_t sdJsonUs = 0;
  uint32_t httpLoopFaultUs = 0;
  uint32_t canSnapshotUs = 0;
  uint32_t canJsonUs = 0;
  uint32_t jsonTotalUs = 0;
  uint32_t responseSendUs = 0;
  uint32_t systemHeapUs = 0;
  uint32_t systemDeviceUs = 0;
  uint32_t systemRuntimeUs = 0;
  uint32_t systemHealthUs = 0;
  uint32_t systemHealthDetailsUs = 0;
  uint32_t systemOtherUs = 0;
  uint32_t systemChipModelUs = 0;
  uint32_t systemChipRevisionUs = 0;
  uint32_t systemCpuFreqUs = 0;
  uint32_t systemFlashSizeUs = 0;
  uint32_t systemSketchSizeUs = 0;
  uint32_t systemFreeSketchUs = 0;
};

// -----------------------------------------------------------------------------
// Forward declarations
// -----------------------------------------------------------------------------

void addEvent(const char *severity, const char *message);
void captureBootCheckpoint(const char *name);
void printBootCheckpoints();
void printEvents();
void printHttpErrors();
void printLoopEvents();
void addHttpError(const char *method, const char *uri, uint16_t statusCode);
void addLoopTimingEvent();
void recordDiagnostic(uint16_t recordId, uint8_t dataType, uint32_t value,
                      uint32_t context = 0, uint8_t flags = 0);
uint32_t diagnosticStringHash(const char *text);
const char *diagnosticRecordName(uint16_t recordId);
const char *diagnosticRecordTypeName(uint8_t dataType);
const char *diagnosticRecordDetail(const DiagnosticRecord &record);
void serviceVerboseDiagnostics();
void recordAlwaysDiagnosticEvent(uint8_t severity, uint16_t code,
                                 const char *message, uint32_t value = 0,
                                 uint32_t context = 0);
bool requestDiagnosticCapture(const char *reason, bool automatic = false);
void serviceDiagnosticCapture();
void failDiagnosticCapture(const char *reason);
String makeDiagnosticCaptureStatusJson();
void handleDiagnosticCaptureRequest();
void handleDiagnosticCaptureStatus();
void printVerboseStatus();
void setVerboseLogging(bool enabled);
void clearVerboseRecords();
String makeVerboseStatusJson();
void handleVerboseStatus();
void handleVerboseStart();
void handleVerboseStop();
void handleVerboseClear();
void handleVerboseFreeze();
void handleVerboseResume();
void handleVerboseDownload();

bool startDiagnosticTest(const char *testId);
void serviceDiagnosticTests();
String makeDiagnosticsJson();
void printDiagnosticTests();
void printDiagnosticTestResult(uint8_t index);
void handleDiagnosticsStatus();
void handleDiagnosticsRun();
void handleDiagnosticsConfirm();

void initializeFaultSystem();
void enqueueFaultEvent(const char *subsystem, const char *eventName,
                       uint16_t code, const char *description);
void setFault(FaultId id, const char *subsystem, uint16_t code, const char *description);
void clearFault(FaultId id, const char *description);
bool isFaultActive(FaultId id);
bool isSubsystemFaultActive(const char *subsystem);
uint8_t getActiveFaultCount();
void serviceFaultLog();
bool initializeFaultLogFile();
bool writeFaultEvent(const FaultEventRecord &record);
void printFaults();
void handleFaults();

void initializeLed();
void updateLed();
void setLedRed(uint8_t brightness);
void setLedColor(uint8_t red, uint8_t green, uint8_t blue);
void requestLedTransition();
const char *getLedPatternText();
void startLedTransitionPattern();
void startLedFaultPattern(uint8_t subsystemIndex);
int findNextFaultSubsystem(int startIndex);

void startWiFi();
void startStationConnection(const String &ssid, const String &password, bool saveCredentials);
void updateWiFiState();
void serviceWiFiEventDiagnostics();
void startMDNSIfNeeded();
void restartMDNS(const char *reason);
void printMDNSStatus();
void recordMDNSLifecycleEvent(const char *severity, const char *eventName,
                              uint16_t code, const char *detail);
void printWebStatus();
void restartWebServer();
void serviceCooperativeTransfer();
bool streamFileCooperatively(File &file, const char *contentType, size_t expectedBytes);
void printWiFiStatus();
void startWiFiScan();
void serviceWiFiScan();
void printWiFiScanResults(int16_t count);

void initializeSDCard();
void remountSDCard();
bool isAllowedSDPath(const String &path, bool allowDirectory);
bool isTextDiagnosticFile(const String &path);
void printSDDirectory(const char *path);
void printSDFile(const char *path, const char *mode, uint16_t lineCount);
void handleFileList();
void handleFileView();
void handleFileDownload();
void handleFileDelete();
void handleResetRequest();
bool finalizeCaptureForReset(uint32_t timeoutMs = 5000);
void requestSoftwareReset(const char *source);
void flushPendingFaultEvents(uint32_t timeoutMs);
void initializeCANController();
void serviceCANLogger();
bool startCANLogging();
bool stopCANLogging(bool reportResult = true);
void printCANLoggingStatus();
String makeCANLoggingJson();
void handleCANLoggingStatus();
void handleCANLoggingStart();
void handleCANLoggingStop();
void handleCANLoggingConfig();
void updateCANState();
void canReceiveTask(void *parameter);
void serviceCANTx();
void handleCANTxStatus();
void handleCANTxStart();
void handleCANTxStop();
String makeCANTxJson();
bool reconfigureTWAI(twai_mode_t mode);
bool reconfigureTWAI(twai_mode_t mode, uint32_t bitrate);
void serviceOBD();
void handleOBDStatus();
void handleOBDStart();
void handleOBDStop();
void handleOBDCodes();
String makeOBDJson();
void enqueueCANTxLogRecord();
void clearCANTxEchoExpectation();
void printCANFrames(uint8_t requestedCount);
String makeCANFramesJson();
const char *getCANStateText();
void refreshSDInformation(StatusJsonTimings *timings = nullptr);
void refreshSDUsageInformation();
bool runSDTest();

void configureWebServer();
void handleRoot();
void handleStatus();
void handleCANFrames();
void handleEvents();
void handleSDTest();
void handleClientError();
void handleHttpErrors();
void handleLoopEvents();
void handleNotFound();

String makeStatusJson(StatusJsonTimings *timings = nullptr);

String makeEventsJson();
String makeHttpErrorsJson();
String makeLoopEventsJson();
String makeFaultsJson();
size_t dashboardHtmlLength();
void sendDashboardHtml();

void serviceSerial();
bool enqueueDeferredSerialCommand(const char *command);
void processSerialCommand(char *command);
void printHelp();
void printStatus();

String formatUptime(uint32_t milliseconds);
String getResetReasonText();
String getArduinoCoreVersion();
void initializeSystemInfoCache();
void initializeSystemNetworkIdentityCache();
String jsonEscape(const String &value);
String getSystemHealth();
String getSystemHealthDetails();
void printSystemHealthDetails();
void recordHttp(const char *method, const char *route, uint32_t startUs, uint16_t statusCode);
void printCommandEcho(const char *command);
void sendHttpResponse(int statusCode, const char *contentType, const String &body);

// -----------------------------------------------------------------------------
// Setup
// -----------------------------------------------------------------------------

void setup() {
  Serial.begin(115200);
  bootMillis = millis();
  initializeSystemInfoCache();
  initializeLed();
  delay(500);

  Serial.println();
  Serial.println(F("================================================"));
  Serial.println(F("SD-CANbus-Logger"));
  Serial.println(F("System initialization"));
  Serial.println(F("================================================"));
  Serial.print(F("Firmware: "));
  Serial.println(FIRMWARE_VERSION);
  Serial.print(F("Build:    "));
  Serial.println(BUILD_LABEL);
  Serial.print(F("Reset:    "));
  Serial.println(systemInfo.resetReason);
  Serial.println();

  initializeFaultSystem();
  recordDiagnostic(DIAG_ID_BOOT, DIAG_TYPE_EVENT, 9, systemInfo.chipRevision);
  addEvent("INFO", "System startup");
  captureBootCheckpoint("Startup");

  // Load saved infrastructure credentials.
  preferencesReady = preferences.begin("netcfg", false);
  if (preferencesReady) {
    configuredStaSsid = preferences.getString("ssid", "");
    configuredStaPassword = preferences.getString("pass", "");
    addEvent("INFO", "Network settings loaded");
  } else {
    addEvent("WARN", "Preferences initialization failed");
  }
  captureBootCheckpoint("Settings loaded");

  // Register event diagnostics before starting either Wi-Fi interface so the
  // AP-start and initial STA connection lifecycle are not missed.
  wifiEventDiagnosticQueue = xQueueCreate(
      WIFI_EVENT_DIAGNOSTIC_QUEUE_LENGTH, sizeof(WiFiEventDiagnosticRecord));
  if (!wifiEventDiagnosticQueue) {
    addEvent("ERROR", "Wi-Fi event diagnostic queue allocation failed");
  }

  WiFi.onEvent(
    [](WiFiEvent_t event, WiFiEventInfo_t info) {
      if (event == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) {
        lastStaDisconnectReason = (int)info.wifi_sta_disconnected.reason;
      }

      bool relevant =
          event == ARDUINO_EVENT_WIFI_AP_START ||
          event == ARDUINO_EVENT_WIFI_AP_STOP ||
          event == ARDUINO_EVENT_WIFI_STA_START ||
          event == ARDUINO_EVENT_WIFI_STA_STOP ||
          event == ARDUINO_EVENT_WIFI_STA_CONNECTED ||
          event == ARDUINO_EVENT_WIFI_STA_GOT_IP ||
          event == ARDUINO_EVENT_WIFI_STA_DISCONNECTED;
      if (!relevant || !wifiEventDiagnosticQueue) return;

      WiFiEventDiagnosticRecord record;
      record.eventId = (int32_t)event;
      record.uptimeMs = millis();
      record.disconnectReason =
          event == ARDUINO_EVENT_WIFI_STA_DISCONNECTED
              ? (int32_t)info.wifi_sta_disconnected.reason : 0;
      if (xQueueSend(wifiEventDiagnosticQueue, &record, 0) == pdTRUE) {
        wifiEventDiagnosticAccepted++;
      } else {
        wifiEventDiagnosticDrops++;
      }
    }
  );

  // Start AP first so a recovery/configuration interface is always available.
  startWiFi();
  initializeSystemNetworkIdentityCache();
  captureBootCheckpoint("Wi-Fi AP started");

  // Initialize SD using the board's documented SPI pin assignments.
  initializeSDCard();
  captureBootCheckpoint("SD initialized");

  initializeCANController();
  captureBootCheckpoint("CAN initialized");

  configureWebServer();
  server.begin();
  webServerStarted = true;
  addEvent("INFO", "HTTP server started");
  captureBootCheckpoint("HTTP started");

  startMDNSIfNeeded();
  addEvent("INFO", "mDNS query RX and response TX counters are not exposed by the public Arduino API");
  addEvent("INFO", "mDNS responder will remain initialized across AP/STA interface changes");
  enqueueFaultEvent("MDNS", "API_LIMIT", 0,
                   "Public Arduino mDNS API exposes no responder query RX or answer TX counters");
  captureBootCheckpoint("mDNS initialized");
  serviceFaultLog();

  Serial.println();
  Serial.println(F("[HTTP] Dashboard and API are ready."));
  Serial.print(F("[HTTP] AP: http://"));
  Serial.print(WiFi.softAPIP());
  Serial.println(F("/"));
  Serial.print(F("[HTTP] mDNS: http://"));
  Serial.print(MDNS_HOSTNAME);
  Serial.println(F(".local/"));
  Serial.println();

  printHelp();
  printStatus();
  printMDNSStatus();
  printBootCheckpoints();
}

// -----------------------------------------------------------------------------
// Main loop and runtime timing
// -----------------------------------------------------------------------------

void loop() {
  uint32_t loopStartUs = micros();

  if (loopPreviousStartUs != 0) {
    loopLastGapUs = loopStartUs - loopPreviousStartUs;
    // A synchronous WebServer transfer is cooperatively serviced in chunks.
    // Exclude its elapsed time from the unserviced-loop-gap metric and report
    // transfer duration separately.
    if (webTransferDurationPreviousLoopUs > 0) {
      loopLastGapUs = loopLastGapUs > webTransferDurationPreviousLoopUs
                        ? loopLastGapUs - webTransferDurationPreviousLoopUs : 0;
      webTransferDurationPreviousLoopUs = 0;
    }
    if (loopLastGapUs > loopMaxGapUs) loopMaxGapUs = loopLastGapUs;

    // At this point loopLastDurationUs belongs to the preceding loop, so the
    // gap and duration describe the same start-to-start interval.
    const uint32_t thresholdUs = loopDiagnosticThresholdMs * 1000UL;
    if (loopLastGapUs >= thresholdUs || loopLastDurationUs >= thresholdUs) {
      addLoopTimingEvent();
    }
  }
  loopPreviousStartUs = loopStartUs;

  server.handleClient();
  serviceSerial();
  serviceWiFiEventDiagnostics();
  updateWiFiState();
  serviceWiFiScan();
  updateCANState();
  serviceCANTx();
  serviceOBD();
  startMDNSIfNeeded();
  serviceFaultLog();  // Diagnostic fault records retain priority over bulk CAN capture writes.
  serviceCANLogger();
  if (canLogQueueDrops > diagnosticCaptureLastDropCount) {
    uint32_t delta = canLogQueueDrops - diagnosticCaptureLastDropCount;
    diagnosticCaptureLastDropCount = canLogQueueDrops;
    recordAlwaysDiagnosticEvent(3, 2, "CAN logging queue drop", delta,
                                canLogQueue ? uxQueueMessagesWaiting(canLogQueue) : 0);
    requestDiagnosticCapture("CAN queue drops", true);
  }
  if (sdWriteFailures > diagnosticCaptureLastSdWriteFailures ||
      sdReadFailures > diagnosticCaptureLastSdReadFailures ||
      sdMountFailures > diagnosticCaptureLastSdMountFailures) {
    diagnosticCaptureLastSdWriteFailures = sdWriteFailures;
    diagnosticCaptureLastSdReadFailures = sdReadFailures;
    diagnosticCaptureLastSdMountFailures = sdMountFailures;
    recordAlwaysDiagnosticEvent(3, 9, "SD operation failure counter increased",
                                sdWriteFailures + sdReadFailures + sdMountFailures, 0);
    requestDiagnosticCapture("SD operation failure", true);
  }
  serviceDiagnosticCapture();
  serviceDiagnosticTests();
  updateLed();

  delay(2);

  uint32_t rawLoopDurationUs = micros() - loopStartUs;
  loopLastDurationUs = rawLoopDurationUs > webTransferDurationCurrentLoopUs
                         ? rawLoopDurationUs - webTransferDurationCurrentLoopUs : 0;
  webTransferDurationPreviousLoopUs = webTransferDurationCurrentLoopUs;
  webTransferDurationCurrentLoopUs = 0;
  if (loopLastDurationUs > loopMaxDurationUs) {
    loopMaxDurationUs = loopLastDurationUs;
  }

  loopCount++;
  serviceVerboseDiagnostics();
}

// -----------------------------------------------------------------------------
// V08c verbose diagnostic recorder
// -----------------------------------------------------------------------------

uint32_t diagnosticStringHash(const char *text) {
  // FNV-1a: stable compact identifier for route/event strings without storing
  // dynamically allocated text in the recorder.
  uint32_t hash = 2166136261UL;
  if (!text) return hash;
  while (*text) {
    hash ^= (uint8_t)*text++;
    hash *= 16777619UL;
  }
  return hash;
}

const char *diagnosticRecordName(uint16_t recordId) {
  switch (recordId) {
    case DIAG_ID_BOOT: return "BOOT";
    case DIAG_ID_EVENT_HASH: return "EVENT_HASH";
    case DIAG_ID_FAULT_STATE: return "FAULT_STATE";
    case DIAG_ID_LOOP_GAP_US: return "LOOP_GAP_US";
    case DIAG_ID_LOOP_DURATION_US: return "LOOP_DURATION_US";
    case DIAG_ID_HTTP_HANDLER_US: return "HTTP_HANDLER_US";
    case DIAG_ID_HTTP_ROUTE_HASH: return "HTTP_ROUTE_HASH";
    case DIAG_ID_HEAP_FREE_BYTES: return "HEAP_FREE_BYTES";
    case DIAG_ID_HEAP_LARGEST_BYTES: return "HEAP_LARGEST_BYTES";
    case DIAG_ID_LOOP_LAST_GAP_US: return "LOOP_LAST_GAP_US";
    case DIAG_ID_LOOP_LAST_DURATION_US: return "LOOP_LAST_DURATION_US";
    case DIAG_ID_WIFI_RSSI_DBM: return "WIFI_RSSI_DBM";
    case DIAG_ID_CAN_FRAMES_RECEIVED: return "CAN_FRAMES_RECEIVED";
    case DIAG_ID_CAN_RECEIVE_ERRORS: return "CAN_RECEIVE_ERRORS";
    case DIAG_ID_CAN_RX_QUEUE_DEPTH: return "CAN_RX_QUEUE_DEPTH";
    case DIAG_ID_CAN_LOG_QUEUE_DEPTH: return "CAN_LOG_QUEUE_DEPTH";
    case DIAG_ID_CAN_LOG_QUEUE_DROPS: return "CAN_LOG_QUEUE_DROPS";
    case DIAG_ID_SD_WRITE_FAILURES: return "SD_WRITE_FAILURES";
    case DIAG_ID_SD_READ_FAILURES: return "SD_READ_FAILURES";
    case DIAG_ID_SD_WRITE_DURATION_MS: return "SD_WRITE_DURATION_MS";
    case DIAG_ID_SD_READ_DURATION_MS: return "SD_READ_DURATION_MS";
    case DIAG_ID_CAN_LOG_WRITE_MS: return "CAN_LOG_WRITE_MS";
    case DIAG_ID_CAN_LOG_BATCH_RECORDS: return "CAN_LOG_BATCH_RECORDS";
    case DIAG_ID_ACTIVE_FAULT_COUNT: return "ACTIVE_FAULT_COUNT";
    case DIAG_ID_HEAP_MIN_FREE_BYTES: return "HEAP_MIN_FREE_BYTES";
    case DIAG_ID_HEAP_INTERNAL_FREE_BYTES: return "HEAP_INTERNAL_FREE_BYTES";
    case DIAG_ID_WIFI_AP_CLIENTS: return "WIFI_AP_CLIENTS";
    case DIAG_ID_WIFI_STA_STATE: return "WIFI_STA_STATE";
    case DIAG_ID_WIFI_DISCONNECTS: return "WIFI_DISCONNECTS";
    case DIAG_ID_SD_MOUNTED: return "SD_MOUNTED";
    case DIAG_ID_SD_MOUNT_FAILURES: return "SD_MOUNT_FAILURES";
    case DIAG_ID_SD_WRITE_OPERATIONS: return "SD_WRITE_OPERATIONS";
    case DIAG_ID_SD_READ_OPERATIONS: return "SD_READ_OPERATIONS";
    case DIAG_ID_SD_LAST_WRITE_MS: return "SD_LAST_WRITE_MS";
    case DIAG_ID_SD_LAST_READ_MS: return "SD_LAST_READ_MS";
    case DIAG_ID_HTTP_REQUESTS: return "HTTP_REQUESTS";
    case DIAG_ID_HTTP_ERRORS: return "HTTP_ERRORS";
    case DIAG_ID_HTTP_CLIENT_ERRORS: return "HTTP_CLIENT_ERRORS";
    case DIAG_ID_LOOP_ITERATIONS: return "LOOP_ITERATIONS";
    case DIAG_ID_LOOP_MAX_DURATION_US: return "LOOP_MAX_DURATION_US";
    case DIAG_ID_LOOP_MAX_GAP_US: return "LOOP_MAX_GAP_US";
    case DIAG_ID_CAN_BUS_OFF_COUNT: return "CAN_BUS_OFF_COUNT";
    case DIAG_ID_CAN_RECOVERY_COUNT: return "CAN_RECOVERY_COUNT";
    case DIAG_ID_CAN_BUS_ERRORS: return "CAN_BUS_ERRORS";
    case DIAG_ID_CAN_DRIVER_MISSED: return "CAN_DRIVER_MISSED";
    case DIAG_ID_CAN_LOG_STATE: return "CAN_LOG_STATE";
    case DIAG_ID_CAN_LOG_FRAMES_WRITTEN: return "CAN_LOG_FRAMES_WRITTEN";
    case DIAG_ID_CAN_LOG_WRITE_FAILURES: return "CAN_LOG_WRITE_FAILURES";
    case DIAG_ID_CAN_LOG_LAST_WRITE_MS: return "CAN_LOG_LAST_WRITE_MS";
    case DIAG_ID_FAULT_QUEUE_DROPS: return "FAULT_QUEUE_DROPS";
    case DIAG_ID_STATUS_SD_REFRESH_US: return "STATUS_SD_REFRESH_US";
    case DIAG_ID_STATUS_SD_CARD_TYPE_US: return "STATUS_SD_CARD_TYPE_US";
    case DIAG_ID_STATUS_SD_CARD_SIZE_US: return "STATUS_SD_CARD_SIZE_US";
    case DIAG_ID_STATUS_SD_TOTAL_BYTES_US: return "STATUS_SD_TOTAL_BYTES_US";
    case DIAG_ID_STATUS_SD_USED_BYTES_US: return "STATUS_SD_USED_BYTES_US";
    case DIAG_ID_STATUS_SYSTEM_MEMORY_US: return "STATUS_SYSTEM_MEMORY_US";
    case DIAG_ID_STATUS_WIFI_US: return "STATUS_WIFI_US";
    case DIAG_ID_STATUS_SD_JSON_US: return "STATUS_SD_JSON_US";
    case DIAG_ID_STATUS_HTTP_LOOP_FAULT_US: return "STATUS_HTTP_LOOP_FAULT_US";
    case DIAG_ID_STATUS_CAN_SNAPSHOT_US: return "STATUS_CAN_SNAPSHOT_US";
    case DIAG_ID_STATUS_CAN_JSON_US: return "STATUS_CAN_JSON_US";
    case DIAG_ID_STATUS_JSON_TOTAL_US: return "STATUS_JSON_TOTAL_US";
    case DIAG_ID_STATUS_RESPONSE_SEND_US: return "STATUS_RESPONSE_SEND_US";
    case DIAG_ID_STATUS_SYS_HEAP_US: return "STATUS_SYS_HEAP_US";
    case DIAG_ID_STATUS_SYS_DEVICE_US: return "STATUS_SYS_DEVICE_US";
    case DIAG_ID_STATUS_SYS_RUNTIME_US: return "STATUS_SYS_RUNTIME_US";
    case DIAG_ID_STATUS_SYS_HEALTH_US: return "STATUS_SYS_HEALTH_US";
    case DIAG_ID_STATUS_SYS_HEALTH_DETAILS_US: return "STATUS_SYS_HEALTH_DETAILS_US";
    case DIAG_ID_STATUS_SYS_OTHER_US: return "STATUS_SYS_OTHER_US";
    case DIAG_ID_STATUS_SYS_CHIP_MODEL_US: return "STATUS_SYS_CHIP_MODEL_US";
    case DIAG_ID_STATUS_SYS_CHIP_REVISION_US: return "STATUS_SYS_CHIP_REVISION_US";
    case DIAG_ID_STATUS_SYS_CPU_FREQ_US: return "STATUS_SYS_CPU_FREQ_US";
    case DIAG_ID_STATUS_SYS_FLASH_SIZE_US: return "STATUS_SYS_FLASH_SIZE_US";
    case DIAG_ID_STATUS_SYS_SKETCH_SIZE_US: return "STATUS_SYS_SKETCH_SIZE_US";
    case DIAG_ID_STATUS_SYS_FREE_SKETCH_US: return "STATUS_SYS_FREE_SKETCH_US";
    case DIAG_ID_MDNS_STARTED: return "MDNS_STARTED";
    case DIAG_ID_MDNS_INTERFACE_MASK: return "MDNS_INTERFACE_MASK";
    case DIAG_ID_MDNS_START_ATTEMPTS: return "MDNS_START_ATTEMPTS";
    case DIAG_ID_MDNS_START_FAILURES: return "MDNS_START_FAILURES";
    case DIAG_ID_MDNS_SERVICE_ADD_FAILURES: return "MDNS_SERVICE_ADD_FAILURES";
    case DIAG_ID_MDNS_INTERFACE_CHANGES: return "MDNS_INTERFACE_CHANGES";
    case DIAG_ID_MDNS_LIFECYCLE_EVENTS: return "MDNS_LIFECYCLE_EVENTS";
    case DIAG_ID_ROOT_HTML_BUILD_US: return "ROOT_HTML_BUILD_US";
    case DIAG_ID_ROOT_RESPONSE_SEND_US: return "ROOT_RESPONSE_SEND_US";
    case DIAG_ID_ROOT_BODY_BYTES: return "ROOT_BODY_BYTES";
    case DIAG_ID_ROOT_HEADER_WRITE_US: return "ROOT_HEADER_WRITE_US";
    case DIAG_ID_ROOT_HEADER_BYTES_REQUESTED: return "ROOT_HEADER_BYTES_REQUESTED";
    case DIAG_ID_ROOT_HEADER_BYTES_ACCEPTED: return "ROOT_HEADER_BYTES_ACCEPTED";
    case DIAG_ID_ROOT_BODY_WRITE_US: return "ROOT_BODY_WRITE_US";
    case DIAG_ID_ROOT_BODY_BYTES_REQUESTED: return "ROOT_BODY_BYTES_REQUESTED";
    case DIAG_ID_ROOT_BODY_BYTES_ACCEPTED: return "ROOT_BODY_BYTES_ACCEPTED";
    case DIAG_ID_ROOT_WRITE_CALLS: return "ROOT_WRITE_CALLS";
    default: return "UNKNOWN";
  }
}

const char *diagnosticRecordTypeName(uint8_t dataType) {
  switch (dataType) {
    case DIAG_TYPE_U32: return "U32";
    case DIAG_TYPE_I32: return "I32";
    case DIAG_TYPE_BOOL: return "BOOL";
    case DIAG_TYPE_EVENT: return "EVENT";
    default: return "UNKNOWN";
  }
}

const char *diagnosticRecordDetail(const DiagnosticRecord &record) {
  if (record.recordId == DIAG_ID_HTTP_ROUTE_HASH) {
    static const char *routes[] = {
      "/", "/api/status", "/api/can-frames", "/api/logging",
      "/api/logging/start", "/api/logging/stop", "/api/events",
      "/api/http-errors", "/api/loop-events", "/api/verbose",
      "/api/verbose/start", "/api/verbose/stop", "/api/verbose/clear",
      "/api/verbose/freeze", "/api/verbose/resume", "/download-verbose",
      "/api/faults", "/api/files", "/api/file", "/download",
      "/api/reset", "/api/test", "/api/client-error"
    };
    for (size_t i = 0; i < sizeof(routes) / sizeof(routes[0]); i++) {
      if (diagnosticStringHash(routes[i]) == record.value) return routes[i];
    }
    return "unknown route hash";
  }
  if (record.recordId == DIAG_ID_EVENT_HASH) return "event message hash; correlate with event history";
  if (record.recordId == DIAG_ID_FAULT_STATE) return record.flags ? "fault active" : "fault recovered";
  if (record.recordId == DIAG_ID_WIFI_RSSI_DBM) return record.context ? "STA connected" : "STA disconnected";
  if (record.recordId == DIAG_ID_WIFI_STA_STATE) {
    switch (record.value) {
      case 0: return "not configured";
      case 1: return "connected";
      case 2: return "connecting";
      case 3: return "manually disconnected";
      default: return "disconnected";
    }
  }
  if (record.recordId == DIAG_ID_CAN_LOG_STATE) {
    switch (record.value) {
      case 1: return "recording";
      case 2: return "stopping/draining";
      default: return "stopped";
    }
  }
  if (record.recordId == DIAG_ID_BOOT) return "firmware boot/enable marker";
  if (record.recordId == DIAG_ID_ROOT_HTML_BUILD_US ||
      record.recordId == DIAG_ID_ROOT_RESPONSE_SEND_US ||
      record.recordId == DIAG_ID_ROOT_BODY_BYTES ||
      record.recordId == DIAG_ID_ROOT_HEADER_WRITE_US ||
      record.recordId == DIAG_ID_ROOT_HEADER_BYTES_REQUESTED ||
      record.recordId == DIAG_ID_ROOT_HEADER_BYTES_ACCEPTED ||
      record.recordId == DIAG_ID_ROOT_BODY_WRITE_US ||
      record.recordId == DIAG_ID_ROOT_BODY_BYTES_REQUESTED ||
      record.recordId == DIAG_ID_ROOT_BODY_BYTES_ACCEPTED ||
      record.recordId == DIAG_ID_ROOT_WRITE_CALLS) {
    if (record.context == diagnosticStringHash("/")) {
      return "route=/; flags=http_status";
    }
    return "flags=http_status";
  }
  return "";
}

void recordDiagnostic(uint16_t recordId, uint8_t dataType, uint32_t value,
                      uint32_t context, uint8_t flags) {
  if (!verboseLoggingEnabled || verboseLoggingFrozen) return;
  uint32_t startedUs = micros();

  DiagnosticRecord record = {};
  record.timestampUs = (uint64_t)esp_timer_get_time();
  record.recordId = recordId;
  record.dataType = dataType;
  record.flags = flags;
  record.value = value;
  record.context = context;

  portENTER_CRITICAL(&diagnosticMux);
  if (verboseLoggingEnabled && !verboseLoggingFrozen) {
    diagnosticRecords[diagnosticRecordHead] = record;
    diagnosticRecordHead = (diagnosticRecordHead + 1) % DIAG_RECORD_CAPACITY;
    if (diagnosticRecordCount < DIAG_RECORD_CAPACITY) {
      diagnosticRecordCount++;
    } else {
      diagnosticRecordsOverwritten++;
    }
    diagnosticRecordsTotal++;
  }
  portEXIT_CRITICAL(&diagnosticMux);
  diagnosticLastRecordCostUs = micros() - startedUs;
  if (diagnosticLastRecordCostUs > diagnosticMaxRecordCostUs) {
    diagnosticMaxRecordCostUs = diagnosticLastRecordCostUs;
  }
}

void serviceVerboseDiagnostics() {
  if (!verboseLoggingEnabled || verboseLoggingFrozen) return;
  uint32_t now = millis();
  if ((uint32_t)(now - diagnosticLastSampleMs) < diagnosticSampleIntervalMs) return;
  diagnosticLastSampleMs = now;
  uint32_t sampleStartedUs = micros();

  // Fixed, low-rate samples. High-value transitions and operation timings are
  // recorded at their source; this sample set captures subsystem trends.
  recordDiagnostic(DIAG_ID_HEAP_FREE_BYTES, DIAG_TYPE_U32, ESP.getFreeHeap());
  recordDiagnostic(DIAG_ID_HEAP_LARGEST_BYTES, DIAG_TYPE_U32,
                   heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
  recordDiagnostic(DIAG_ID_LOOP_LAST_GAP_US, DIAG_TYPE_U32, loopLastGapUs);
  recordDiagnostic(DIAG_ID_LOOP_LAST_DURATION_US, DIAG_TYPE_U32, loopLastDurationUs);
  uint32_t canFramesSnapshot, canReceiveErrorsSnapshot, canQueueDepthSnapshot;
  portENTER_CRITICAL(&canMux);
  canFramesSnapshot = canFramesReceived;
  canReceiveErrorsSnapshot = canReceiveErrors;
  canQueueDepthSnapshot = canDriverRxQueueDepth;
  portEXIT_CRITICAL(&canMux);
  recordDiagnostic(DIAG_ID_WIFI_RSSI_DBM, DIAG_TYPE_I32,
                   (uint32_t)(int32_t)(wifiStaConnected ? WiFi.RSSI() : -127),
                   wifiStaConnected ? 1 : 0);
  recordDiagnostic(DIAG_ID_CAN_FRAMES_RECEIVED, DIAG_TYPE_U32, canFramesSnapshot);
  recordDiagnostic(DIAG_ID_CAN_RECEIVE_ERRORS, DIAG_TYPE_U32, canReceiveErrorsSnapshot);
  recordDiagnostic(DIAG_ID_CAN_RX_QUEUE_DEPTH, DIAG_TYPE_U32, canQueueDepthSnapshot);
  recordDiagnostic(DIAG_ID_CAN_LOG_QUEUE_DEPTH, DIAG_TYPE_U32,
                   canLogQueue ? uxQueueMessagesWaiting(canLogQueue) : 0);
  recordDiagnostic(DIAG_ID_CAN_LOG_QUEUE_DROPS, DIAG_TYPE_U32, canLogQueueDrops);
  recordDiagnostic(DIAG_ID_SD_WRITE_FAILURES, DIAG_TYPE_U32, sdWriteFailures);
  recordDiagnostic(DIAG_ID_SD_READ_FAILURES, DIAG_TYPE_U32, sdReadFailures);
  recordDiagnostic(DIAG_ID_ACTIVE_FAULT_COUNT, DIAG_TYPE_U32, getActiveFaultCount());

  if ((uint32_t)(now - diagnosticLastSlowSampleMs) >= DIAG_SLOW_SAMPLE_INTERVAL_MS) {
    diagnosticLastSlowSampleMs = now;
    recordDiagnostic(DIAG_ID_HEAP_MIN_FREE_BYTES, DIAG_TYPE_U32, ESP.getMinFreeHeap());
    recordDiagnostic(DIAG_ID_HEAP_INTERNAL_FREE_BYTES, DIAG_TYPE_U32,
                     heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    recordDiagnostic(DIAG_ID_WIFI_AP_CLIENTS, DIAG_TYPE_U32, WiFi.softAPgetStationNum());
    uint32_t staState = wifiStaConnected ? 1 : (wifiStaConnecting ? 2 :
                         (wifiStaManuallyDisconnected ? 3 :
                         (configuredStaSsid.length() == 0 ? 0 : 4)));
    recordDiagnostic(DIAG_ID_WIFI_STA_STATE, DIAG_TYPE_U32, staState,
                     (uint32_t)(lastStaDisconnectReason + 1));
    recordDiagnostic(DIAG_ID_WIFI_DISCONNECTS, DIAG_TYPE_U32, staDisconnectCount);
    recordDiagnostic(DIAG_ID_SD_MOUNTED, DIAG_TYPE_BOOL, sdReady ? 1 : 0);
    recordDiagnostic(DIAG_ID_SD_MOUNT_FAILURES, DIAG_TYPE_U32, sdMountFailures);
    recordDiagnostic(DIAG_ID_SD_WRITE_OPERATIONS, DIAG_TYPE_U32, sdWriteOperations);
    recordDiagnostic(DIAG_ID_SD_READ_OPERATIONS, DIAG_TYPE_U32, sdReadOperations);
    recordDiagnostic(DIAG_ID_SD_LAST_WRITE_MS, DIAG_TYPE_U32, sdLastWriteDurationMs);
    recordDiagnostic(DIAG_ID_SD_LAST_READ_MS, DIAG_TYPE_U32, sdLastReadDurationMs);
    recordDiagnostic(DIAG_ID_HTTP_REQUESTS, DIAG_TYPE_U32, httpRequests);
    recordDiagnostic(DIAG_ID_HTTP_ERRORS, DIAG_TYPE_U32, httpErrorResponses);
    recordDiagnostic(DIAG_ID_HTTP_CLIENT_ERRORS, DIAG_TYPE_U32, httpClientErrorReports);
    recordDiagnostic(DIAG_ID_LOOP_ITERATIONS, DIAG_TYPE_U32, loopCount);
    recordDiagnostic(DIAG_ID_LOOP_MAX_DURATION_US, DIAG_TYPE_U32, loopMaxDurationUs);
    recordDiagnostic(DIAG_ID_LOOP_MAX_GAP_US, DIAG_TYPE_U32, loopMaxGapUs);
    recordDiagnostic(DIAG_ID_CAN_BUS_OFF_COUNT, DIAG_TYPE_U32, canBusOffCount);
    recordDiagnostic(DIAG_ID_CAN_RECOVERY_COUNT, DIAG_TYPE_U32, canRecoveryCount);
    recordDiagnostic(DIAG_ID_CAN_BUS_ERRORS, DIAG_TYPE_U32, canDriverBusErrorCount);
    recordDiagnostic(DIAG_ID_CAN_DRIVER_MISSED, DIAG_TYPE_U32,
                     canDriverRxMissedCount + canDriverRxOverrunCount);
    recordDiagnostic(DIAG_ID_CAN_LOG_STATE, DIAG_TYPE_BOOL,
                     canLoggingActive ? 1 : (canLoggingStopping ? 2 : (canLogRotating ? 3 : 0)));
    recordDiagnostic(DIAG_ID_CAN_LOG_FRAMES_WRITTEN, DIAG_TYPE_U32, canLogFramesWritten);
    recordDiagnostic(DIAG_ID_CAN_LOG_WRITE_FAILURES, DIAG_TYPE_U32, canLogWriteFailures);
    recordDiagnostic(DIAG_ID_CAN_LOG_LAST_WRITE_MS, DIAG_TYPE_U32, canLogLastWriteMs);
    recordDiagnostic(DIAG_ID_FAULT_QUEUE_DROPS, DIAG_TYPE_U32, faultQueueDropCount);
    int8_t mdnsMask = (wifiApStarted ? 1 : 0) | (wifiStaConnected ? 2 : 0);
    recordDiagnostic(DIAG_ID_MDNS_STARTED, DIAG_TYPE_BOOL, mdnsStarted ? 1 : 0);
    recordDiagnostic(DIAG_ID_MDNS_INTERFACE_MASK, DIAG_TYPE_I32,
                     (uint32_t)(int32_t)mdnsMask);
    recordDiagnostic(DIAG_ID_MDNS_START_ATTEMPTS, DIAG_TYPE_U32, mdnsStartAttempts);
    recordDiagnostic(DIAG_ID_MDNS_START_FAILURES, DIAG_TYPE_U32, mdnsStartFailures);
    recordDiagnostic(DIAG_ID_MDNS_SERVICE_ADD_FAILURES, DIAG_TYPE_U32,
                     mdnsServiceAddFailures);
    recordDiagnostic(DIAG_ID_MDNS_INTERFACE_CHANGES, DIAG_TYPE_U32,
                     mdnsInterfaceChangeCount);
    recordDiagnostic(DIAG_ID_MDNS_LIFECYCLE_EVENTS, DIAG_TYPE_U32,
                     mdnsLifecycleEventCount);
  }

  diagnosticLastSampleCostUs = micros() - sampleStartedUs;
  if (diagnosticLastSampleCostUs > diagnosticMaxSampleCostUs) {
    diagnosticMaxSampleCostUs = diagnosticLastSampleCostUs;
  }
}

String makeDiagnosticCaptureStatusJson() {
  String j = "{\"pending\":" + String(diagnosticCapturePending ? "true" : "false");
  j += ",\"writing\":" + String(diagnosticCaptureWriting ? "true" : "false");
  j += ",\"automatic\":" + String(diagnosticCaptureAutomatic ? "true" : "false");
  j += ",\"reason\":\"" + jsonEscape(String(diagnosticCaptureReason)) + "\"";
  j += ",\"file\":\"" + jsonEscape(String(diagnosticCapturePath)) + "\"";
  j += ",\"requests\":" + String(diagnosticCaptureRequests);
  j += ",\"completed\":" + String(diagnosticCaptureCompleted);
  j += ",\"failures\":" + String(diagnosticCaptureFailures);
  j += ",\"coalesced\":" + String(diagnosticCaptureCoalesced);
  j += ",\"lastDurationMs\":" + String(diagnosticCaptureLastDurationMs);
  j += ",\"lastEvents\":" + String(diagnosticCaptureLastEvents);
  j += ",\"lastRecords\":" + String(diagnosticCaptureLastRecords) + "}";
  return j;
}

bool requestDiagnosticCapture(const char *reason, bool automatic) {
  uint32_t now = millis();
  if (diagnosticCapturePending || diagnosticCaptureWriting) {
    diagnosticCaptureCoalesced++;
    diagnosticCapturePendingTriggers++;
    return true; // Existing snapshot will contain the evidence; do not queue a duplicate.
  }
  if (automatic && diagnosticCaptureLastMs != 0 &&
      (uint32_t)(now - diagnosticCaptureLastMs) < DIAG_CAPTURE_COOLDOWN_MS) {
    diagnosticCaptureCoalesced++;
    return false;
  }
  diagnosticCapturePending = true;
  diagnosticCaptureAutomatic = automatic;
  diagnosticCaptureRequests++;
  diagnosticCapturePendingTriggers = 1;
  snprintf(diagnosticCaptureReason, sizeof(diagnosticCaptureReason), "%s",
           reason ? reason : (automatic ? "Automatic trigger" : "Manual request"));
  diagnosticCaptureLastMs = now;
  diagnosticCaptureEventSnapshotCount = alwaysEventCount;
  uint8_t firstEvent = (alwaysEventHead + ALWAYS_EVENT_CAPACITY - alwaysEventCount) % ALWAYS_EVENT_CAPACITY;
  for (uint8_t i = 0; i < diagnosticCaptureEventSnapshotCount; ++i)
    diagnosticCaptureEventSnapshot[i] = alwaysEvents[(firstEvent + i) % ALWAYS_EVENT_CAPACITY];

  portENTER_CRITICAL(&diagnosticMux);
  diagnosticCaptureRecordSnapshotCount = diagnosticRecordCount;
  uint16_t firstRecord = (diagnosticRecordHead + DIAG_RECORD_CAPACITY - diagnosticRecordCount) % DIAG_RECORD_CAPACITY;
  for (uint16_t i = 0; i < diagnosticCaptureRecordSnapshotCount; ++i)
    diagnosticCaptureRecordSnapshot[i] = diagnosticRecords[(firstRecord + i) % DIAG_RECORD_CAPACITY];
  portEXIT_CRITICAL(&diagnosticMux);

  diagnosticCaptureEventIndex = 0;
  diagnosticCaptureRecordIndex = 0;
  diagnosticCaptureLastEvents = diagnosticCaptureEventSnapshotCount;
  diagnosticCaptureLastRecords = diagnosticCaptureRecordSnapshotCount;
  diagnosticCaptureStartedMs = 0;
  diagnosticCaptureSummary = "key,value\r\n";
  diagnosticCaptureSummary += "firmware," + String(FIRMWARE_VERSION) + "\r\n";
  diagnosticCaptureSummary += "build," + String(BUILD_LABEL) + "\r\n";
  diagnosticCaptureSummary += "boot_id," + String(faultBootId) + "\r\n";
  diagnosticCaptureSummary += "uptime_ms," + String(millis() - bootMillis) + "\r\n";
  diagnosticCaptureSummary += "reset_reason," + systemInfo.resetReason + "\r\n";
  diagnosticCaptureSummary += "capture_reason," + String(diagnosticCaptureReason) + "\r\n";
  diagnosticCaptureSummary += "capture_type," + String(automatic ? "automatic" : "manual") + "\r\n";
  diagnosticCaptureSummary += "free_heap," + String(ESP.getFreeHeap()) + "\r\n";
  diagnosticCaptureSummary += "minimum_free_heap," + String(ESP.getMinFreeHeap()) + "\r\n";
  diagnosticCaptureSummary += "largest_free_block," + String(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT)) + "\r\n";
  diagnosticCaptureSummary += "wifi_ap_clients," + String(WiFi.softAPgetStationNum()) + "\r\n";
  diagnosticCaptureSummary += "wifi_sta_connected," + String(wifiStaConnected ? 1 : 0) + "\r\n";
  diagnosticCaptureSummary += "can_logging_active," + String(canLoggingActive ? 1 : 0) + "\r\n";
  diagnosticCaptureSummary += "can_logging_stopping," + String(canLoggingStopping ? 1 : 0) + "\r\n";
  diagnosticCaptureSummary += "can_logging_rotating," + String(canLogRotating ? 1 : 0) + "\r\n";
  diagnosticCaptureSummary += "can_frames_received," + String(canFramesReceived) + "\r\n";
  diagnosticCaptureSummary += "can_frames_written," + String(canLogFramesWritten) + "\r\n";
  diagnosticCaptureSummary += "can_queue_depth," + String(canLogQueue ? uxQueueMessagesWaiting(canLogQueue) : 0) + "\r\n";
  diagnosticCaptureSummary += "can_queue_high_water," + String(canLogQueueHighWater) + "\r\n";
  diagnosticCaptureSummary += "can_queue_drops," + String(canLogQueueDrops) + "\r\n";
  diagnosticCaptureSummary += "can_write_failures," + String(canLogWriteFailures) + "\r\n";
  diagnosticCaptureSummary += "can_last_write_ms," + String(canLogLastWriteMs) + "\r\n";
  diagnosticCaptureSummary += "can_max_write_ms," + String(canLogMaxWriteMs) + "\r\n";
  diagnosticCaptureSummary += "sd_mounted," + String(sdReady ? 1 : 0) + "\r\n";
  diagnosticCaptureSummary += "sd_write_failures," + String(sdWriteFailures) + "\r\n";
  diagnosticCaptureSummary += "sd_read_failures," + String(sdReadFailures) + "\r\n";
  diagnosticCaptureSummary += "http_requests," + String(httpRequests) + "\r\n";
  diagnosticCaptureSummary += "http_max_duration_us," + String(httpMaxDurationUs) + "\r\n";
  diagnosticCaptureSummary += "http_max_route," + String(httpMaxRoute) + "\r\n";
  diagnosticCaptureSummary += "http_root_last_build_us," + String(httpRootLastBuildUs) + "\r\n";
  diagnosticCaptureSummary += "http_root_last_send_us," + String(httpRootLastSendUs) + "\r\n";
  diagnosticCaptureSummary += "http_root_last_body_bytes," + String(httpRootLastBodyBytes) + "\r\n";
  diagnosticCaptureSummary += "http_root_header_requested_bytes," + String(httpRootLastHeaderRequestedBytes) + "\r\n";
  diagnosticCaptureSummary += "http_root_header_accepted_bytes," + String(httpRootLastHeaderAcceptedBytes) + "\r\n";
  diagnosticCaptureSummary += "http_root_header_write_us," + String(httpRootLastHeaderWriteUs) + "\r\n";
  diagnosticCaptureSummary += "http_root_body_requested_bytes," + String(httpRootLastBodyRequestedBytes) + "\r\n";
  diagnosticCaptureSummary += "http_root_body_accepted_bytes," + String(httpRootLastBodyAcceptedBytes) + "\r\n";
  diagnosticCaptureSummary += "http_root_body_write_us," + String(httpRootLastBodyWriteUs) + "\r\n";
  diagnosticCaptureSummary += "http_root_write_calls," + String(httpRootLastWriteCalls) + "\r\n";
  diagnosticCaptureSummary += "loop_max_duration_us," + String(loopMaxDurationUs) + "\r\n";
  diagnosticCaptureSummary += "loop_max_gap_us," + String(loopMaxGapUs) + "\r\n";
  diagnosticCaptureSummary += "loop_threshold_ms," + String(loopDiagnosticThresholdMs) + "\r\n";
  diagnosticCaptureSummary += "active_fault_count," + String(getActiveFaultCount()) + "\r\n";
  for (uint8_t i = 0; i < FAULT_ID_COUNT; ++i) {
    if (!activeFaults[i].active) continue;
    String faultText = String(activeFaults[i].subsystem) + ":" + String(activeFaults[i].code) + ":" + String(activeFaults[i].description);
    faultText.replace(",", ";"); faultText.replace("\r", " "); faultText.replace("\n", " ");
    diagnosticCaptureSummary += "active_fault," + faultText + "\r\n";
  }
  diagnosticCaptureSummary += "event_history_overwrites," + String(alwaysEventOverwrites) + "\r\n";
  diagnosticCaptureSummary += "verbose_records_overwritten," + String(diagnosticRecordsOverwritten) + "\r\n";
  diagnosticCaptureSummary += "coalesced_triggers," + String(diagnosticCapturePendingTriggers - 1) + "\r\n";
  return true;
}

void failDiagnosticCapture(const char *reason) {
  if (diagnosticCaptureFile) {
    sdOperationActive = true;
    diagnosticCaptureFile.close();
    sdOperationActive = false;
  }
  diagnosticCaptureWriting = false;
  diagnosticCapturePending = false;
  diagnosticCaptureFailures++;
  recordAlwaysDiagnosticEvent(3, 10, reason ? reason : "Diagnostic snapshot write failed", 0, 0);
}

void serviceDiagnosticCapture() {
  if (!diagnosticCapturePending && !diagnosticCaptureWriting) return;
  if (canLoggingActive || canLoggingStopping || canLogRotating || canLogFileOpen || sdOperationActive) return;
  if (!sdReady) {
    if (diagnosticCaptureWriting) {
      diagnosticCaptureFile.close();
      diagnosticCaptureWriting = false;
      diagnosticCapturePending = false;
      diagnosticCaptureFailures++;
      recordAlwaysDiagnosticEvent(3, 5, "Diagnostic snapshot interrupted: SD unavailable", 0, 0);
    }
    // Retain a pending request in RAM until the SD card is mounted again.
    return;
  }

  if (diagnosticCapturePending && !diagnosticCaptureWriting) {
    char path[40];
    bool found = false;
    for (uint32_t n = 1; n <= 99999; ++n) {
      snprintf(path, sizeof(path), "/diag/DIAG_%05lu.CSV", (unsigned long)n);
      if (!SD.exists(path)) { found = true; diagnosticCaptureSequence = n; break; }
    }
    if (!found) {
      diagnosticCapturePending = false;
      diagnosticCaptureFailures++;
      recordAlwaysDiagnosticEvent(3, 6, "Diagnostic snapshot failed: no filename available", 0, 0);
      return;
    }
    sdOperationActive = true;
    diagnosticCaptureFile = SD.open(path, FILE_WRITE);
    if (!diagnosticCaptureFile) {
      sdOperationActive = false;
      diagnosticCapturePending = false;
      diagnosticCaptureFailures++;
      recordAlwaysDiagnosticEvent(3, 7, "Diagnostic snapshot file open failed", 0, 0);
      return;
    }
    snprintf(diagnosticCapturePath, sizeof(diagnosticCapturePath), "%s", path);
    diagnosticCaptureFile.print(diagnosticCaptureSummary);
    diagnosticCaptureFile.println();
    diagnosticCaptureFile.println("section,event_uptime_us,severity,code,value,context,message");
    diagnosticCaptureFile.flush();
    bool headerWriteFailed = diagnosticCaptureFile.getWriteError() != 0;
    sdOperationActive = false;
    if (headerWriteFailed) {
      failDiagnosticCapture("Diagnostic snapshot header write failed");
      return;
    }
    diagnosticCaptureWriting = true;
    diagnosticCapturePending = false;
    diagnosticCaptureStartedMs = millis();
    return;
  }

  sdOperationActive = true;
  uint8_t rows = 0;
  while (rows < DIAG_CAPTURE_RECORDS_PER_LOOP &&
         diagnosticCaptureEventIndex < diagnosticCaptureEventSnapshotCount) {
    const AlwaysDiagnosticEvent &e = diagnosticCaptureEventSnapshot[diagnosticCaptureEventIndex++];
    diagnosticCaptureFile.print("event,");
    diagnosticCaptureFile.print((unsigned long long)e.timestampUs); diagnosticCaptureFile.print(',');
    diagnosticCaptureFile.print(e.severity); diagnosticCaptureFile.print(',');
    diagnosticCaptureFile.print(e.code); diagnosticCaptureFile.print(',');
    diagnosticCaptureFile.print(e.value); diagnosticCaptureFile.print(',');
    diagnosticCaptureFile.print(e.context); diagnosticCaptureFile.print(',');
    String msg(e.message); msg.replace(",", ";"); msg.replace("\r", " "); msg.replace("\n", " ");
    diagnosticCaptureFile.println(msg);
    rows++;
  }
  while (rows < DIAG_CAPTURE_RECORDS_PER_LOOP &&
         diagnosticCaptureEventIndex >= diagnosticCaptureEventSnapshotCount &&
         diagnosticCaptureRecordIndex < diagnosticCaptureRecordSnapshotCount) {
    const DiagnosticRecord &r = diagnosticCaptureRecordSnapshot[diagnosticCaptureRecordIndex++];
    diagnosticCaptureFile.print("record,");
    diagnosticCaptureFile.print((unsigned long long)r.timestampUs); diagnosticCaptureFile.print(",,");
    diagnosticCaptureFile.print(r.recordId); diagnosticCaptureFile.print(',');
    diagnosticCaptureFile.print(r.value); diagnosticCaptureFile.print(',');
    diagnosticCaptureFile.print(r.context); diagnosticCaptureFile.print(',');
    diagnosticCaptureFile.println(diagnosticRecordName(r.recordId));
    rows++;
  }
  diagnosticCaptureFile.flush();
  bool batchWriteFailed = diagnosticCaptureFile.getWriteError() != 0;
  sdOperationActive = false;
  if (batchWriteFailed) {
    failDiagnosticCapture("Diagnostic snapshot data write failed");
    return;
  }

  if (diagnosticCaptureEventIndex >= diagnosticCaptureEventSnapshotCount &&
      diagnosticCaptureRecordIndex >= diagnosticCaptureRecordSnapshotCount) {
    sdOperationActive = true;
    diagnosticCaptureFile.close();
    sdOperationActive = false;
    diagnosticCaptureWriting = false;
    diagnosticCaptureCompleted++;
    diagnosticCaptureLastDurationMs = millis() - diagnosticCaptureStartedMs;
    diagnosticCapturePendingTriggers = 0;
    recordAlwaysDiagnosticEvent(1, 8, "Diagnostic snapshot saved", diagnosticCaptureLastDurationMs,
                                diagnosticCaptureLastRecords);
    addEvent("INFO", "Diagnostic snapshot saved to SD");
    refreshSDUsageInformation();
  }
}

void handleDiagnosticCaptureRequest() {
  uint32_t started = micros();
  bool accepted = requestDiagnosticCapture("Manual browser request", false);
  sendHttpResponse(accepted ? 202 : 409, "application/json", makeDiagnosticCaptureStatusJson());
  recordHttp("POST", "/api/diag-capture", started, accepted ? 202 : 409);
}

void handleDiagnosticCaptureStatus() {
  uint32_t started = micros();
  sendHttpResponse(200, "application/json", makeDiagnosticCaptureStatusJson());
  recordHttp("GET", "/api/diag-capture/status", started, 200);
}

void setVerboseLogging(bool enabled) {
  if (enabled) {
    verboseLoggingEnabled = true;
    verboseLoggingFrozen = false;
    diagnosticLastSampleMs = 0;
    recordDiagnostic(DIAG_ID_BOOT, DIAG_TYPE_EVENT, 8, 0, 1);
    addEvent("INFO", "Verbose diagnostic recording enabled");
  } else {
    addEvent("INFO", "Verbose diagnostic recording disabled");
    verboseLoggingEnabled = false;
    verboseLoggingFrozen = false;
  }
  if (diagnosticPreferences.begin("diagcfg", false)) {
    diagnosticPreferences.putBool("verbose", enabled);
    diagnosticPreferences.end();
  }
}

void clearVerboseRecords() {
  portENTER_CRITICAL(&diagnosticMux);
  diagnosticRecordHead = 0;
  diagnosticRecordCount = 0;
  diagnosticClearCount++;
  portEXIT_CRITICAL(&diagnosticMux);
  addEvent("INFO", "Verbose diagnostic buffer cleared");
}

void printVerboseStatus() {
  uint16_t count;
  uint32_t total, overwritten, clears;
  portENTER_CRITICAL(&diagnosticMux);
  count = diagnosticRecordCount;
  total = diagnosticRecordsTotal;
  overwritten = diagnosticRecordsOverwritten;
  clears = diagnosticClearCount;
  portEXIT_CRITICAL(&diagnosticMux);
  Serial.println();
  Serial.println(F("VERBOSE DIAGNOSTIC RECORDER"));
  Serial.println(F("---------------------------"));
  Serial.print(F("State:                 "));
  Serial.println(!verboseLoggingEnabled ? F("DISABLED") :
                 (verboseLoggingFrozen ? F("FROZEN") : F("RECORDING")));
  Serial.print(F("Records retained:      ")); Serial.print(count);
  Serial.print('/'); Serial.println(DIAG_RECORD_CAPACITY);
  Serial.print(F("Records total:         ")); Serial.println(total);
  Serial.print(F("Records overwritten:   ")); Serial.println(overwritten);
  Serial.print(F("Buffer clears:         ")); Serial.println(clears);
  Serial.print(F("Buffer memory:         ")); Serial.print(sizeof(diagnosticRecords)); Serial.println(F(" bytes"));
  Serial.print(F("Sample interval:       ")); Serial.print(diagnosticSampleIntervalMs); Serial.println(F(" ms"));
  Serial.print(F("Loop event threshold:  ")); Serial.print(loopDiagnosticThresholdMs); Serial.println(F(" ms"));
  Serial.print(F("Format version:        ")); Serial.println(DIAG_RECORD_FORMAT_VERSION);
  Serial.print(F("Record cost last/max:  ")); Serial.print(diagnosticLastRecordCostUs);
  Serial.print(F(" / ")); Serial.print(diagnosticMaxRecordCostUs); Serial.println(F(" us"));
  Serial.print(F("Sample cost last/max:  ")); Serial.print(diagnosticLastSampleCostUs);
  Serial.print(F(" / ")); Serial.print(diagnosticMaxSampleCostUs); Serial.println(F(" us"));
  Serial.println();
}

String makeVerboseStatusJson() {
  uint16_t count;
  uint32_t total, overwritten, clears;
  portENTER_CRITICAL(&diagnosticMux);
  count = diagnosticRecordCount;
  total = diagnosticRecordsTotal;
  overwritten = diagnosticRecordsOverwritten;
  clears = diagnosticClearCount;
  portEXIT_CRITICAL(&diagnosticMux);
  String json = "{\"enabled\":" + String(verboseLoggingEnabled ? "true" : "false");
  json += ",\"frozen\":" + String(verboseLoggingFrozen ? "true" : "false");
  json += ",\"records\":" + String(count);
  json += ",\"capacity\":" + String(DIAG_RECORD_CAPACITY);
  json += ",\"total\":" + String(total);
  json += ",\"overwritten\":" + String(overwritten);
  json += ",\"clears\":" + String(clears);
  json += ",\"recordSize\":" + String(sizeof(DiagnosticRecord));
  json += ",\"bufferBytes\":" + String(sizeof(diagnosticRecords));
  json += ",\"sampleIntervalMs\":" + String(diagnosticSampleIntervalMs);
  json += ",\"slowSampleIntervalMs\":" + String(DIAG_SLOW_SAMPLE_INTERVAL_MS);
  json += ",\"loopThresholdMs\":" + String(loopDiagnosticThresholdMs);
  json += ",\"formatVersion\":" + String(DIAG_RECORD_FORMAT_VERSION);
  json += ",\"lastRecordCostUs\":" + String(diagnosticLastRecordCostUs);
  json += ",\"maxRecordCostUs\":" + String(diagnosticMaxRecordCostUs);
  json += ",\"lastSampleCostUs\":" + String(diagnosticLastSampleCostUs);
  json += ",\"maxSampleCostUs\":" + String(diagnosticMaxSampleCostUs) + "}";
  return json;
}

// -----------------------------------------------------------------------------
// Diagnostic event history
// -----------------------------------------------------------------------------
// -----------------------------------------------------------------------------

void recordAlwaysDiagnosticEvent(uint8_t severity, uint16_t code,
                                 const char *message, uint32_t value,
                                 uint32_t context) {
  AlwaysDiagnosticEvent &e = alwaysEvents[alwaysEventHead];
  e.timestampUs = (uint64_t)esp_timer_get_time();
  e.code = code;
  e.severity = severity;
  e.value = value;
  e.context = context;
  snprintf(e.message, sizeof(e.message), "%s", message ? message : "");
  alwaysEventHead = (alwaysEventHead + 1) % ALWAYS_EVENT_CAPACITY;
  if (alwaysEventCount < ALWAYS_EVENT_CAPACITY) alwaysEventCount++;
  else alwaysEventOverwrites++;
}

void addEvent(const char *severity, const char *message) {
  DiagnosticEvent &event = eventHistory[eventHead];

  event.uptimeMs = millis() - bootMillis;
  snprintf(event.severity, sizeof(event.severity), "%s", severity);
  snprintf(event.message, sizeof(event.message), "%s", message);

  eventHead = (eventHead + 1) % EVENT_HISTORY_SIZE;
  if (eventCount < EVENT_HISTORY_SIZE) eventCount++;
  uint32_t severityCode = !strcmp(severity, "ERROR") ? 3 :
                          !strcmp(severity, "WARN") ? 2 : 1;
  recordDiagnostic(DIAG_ID_EVENT_HASH, DIAG_TYPE_EVENT,
                   diagnosticStringHash(message), severityCode);
  uint8_t severityLevel = !strcmp(severity, "ERROR") ? 3 :
                          !strcmp(severity, "WARN") ? 2 : 1;
  recordAlwaysDiagnosticEvent(severityLevel, 1, message, severityCode, 0);
  if (severityLevel == 3) requestDiagnosticCapture(message, true);
}

void printEvents() {
  Serial.println();
  Serial.println(F("RECENT DIAGNOSTIC EVENTS"));
  Serial.println(F("------------------------"));

  if (eventCount == 0) {
    Serial.println(F("No events recorded."));
    return;
  }

  uint8_t first = (eventHead + EVENT_HISTORY_SIZE - eventCount) % EVENT_HISTORY_SIZE;

  for (uint8_t i = 0; i < eventCount; i++) {
    uint8_t index = (first + i) % EVENT_HISTORY_SIZE;
    const DiagnosticEvent &event = eventHistory[index];

    Serial.print(formatUptime(event.uptimeMs));
    Serial.print(F("  "));
    Serial.print(event.severity);
    Serial.print(F("  "));
    Serial.println(event.message);
  }
  Serial.println();
}

void addHttpError(const char *method, const char *uri, uint16_t statusCode) {
  HttpErrorRecord &record = httpErrorHistory[httpErrorHead];
  record.uptimeMs = millis() - bootMillis;
  record.statusCode = statusCode;
  snprintf(record.method, sizeof(record.method), "%s", method);
  snprintf(record.uri, sizeof(record.uri), "%s", uri);
  httpErrorHead = (httpErrorHead + 1) % HTTP_ERROR_HISTORY_SIZE;
  if (httpErrorCount < HTTP_ERROR_HISTORY_SIZE) httpErrorCount++;
}

void printHttpErrors() {
  Serial.println();
  Serial.println(F("RECENT HTTP ERROR HISTORY"));
  Serial.println(F("-------------------------"));
  if (!httpErrorCount) {
    Serial.println(F("No HTTP error responses recorded."));
    return;
  }
  uint8_t first = (httpErrorHead + HTTP_ERROR_HISTORY_SIZE - httpErrorCount) % HTTP_ERROR_HISTORY_SIZE;
  for (uint8_t i = 0; i < httpErrorCount; i++) {
    const HttpErrorRecord &r = httpErrorHistory[(first + i) % HTTP_ERROR_HISTORY_SIZE];
    Serial.print(formatUptime(r.uptimeMs)); Serial.print(F("  "));
    Serial.print(r.method); Serial.print(' '); Serial.print(r.uri);
    Serial.print(F("  HTTP ")); Serial.println(r.statusCode);
  }
  Serial.println();
}

void addLoopTimingEvent() {
  LoopTimingRecord &record = loopEventHistory[loopEventHead];
  record.uptimeMs = millis() - bootMillis;
  record.gapUs = loopLastGapUs;
  record.durationUs = loopLastDurationUs;
  record.relatedHttpStatus = httpLastStatusCode;
  snprintf(record.relatedHttpRoute, sizeof(record.relatedHttpRoute), "%s", httpLastRoute);
  loopEventHead = (loopEventHead + 1) % LOOP_EVENT_HISTORY_SIZE;
  if (loopEventCount < LOOP_EVENT_HISTORY_SIZE) loopEventCount++;
  loopTimingEventCount++;
  recordAlwaysDiagnosticEvent(2, 3, "Main loop timing threshold exceeded", loopLastGapUs, loopLastDurationUs);
  requestDiagnosticCapture("Loop timing threshold", true);
  recordDiagnostic(DIAG_ID_LOOP_GAP_US, DIAG_TYPE_U32, loopLastGapUs, httpLastStatusCode);
  recordDiagnostic(DIAG_ID_LOOP_DURATION_US, DIAG_TYPE_U32, loopLastDurationUs,
                   diagnosticStringHash(httpLastRoute));
}

void printLoopEvents() {
  Serial.println();
  Serial.printf("RECENT LOOP TIMING EVENTS (threshold %lu ms)\n",
                (unsigned long)loopDiagnosticThresholdMs);
  Serial.println(F("------------------------------------------------"));
  if (!loopEventCount) {
    Serial.println(F("No loop timing events recorded."));
    return;
  }
  uint8_t first = (loopEventHead + LOOP_EVENT_HISTORY_SIZE - loopEventCount) % LOOP_EVENT_HISTORY_SIZE;
  for (uint8_t i = 0; i < loopEventCount; i++) {
    const LoopTimingRecord &r = loopEventHistory[(first + i) % LOOP_EVENT_HISTORY_SIZE];
    Serial.print(formatUptime(r.uptimeMs));
    Serial.print(F("  gap=")); Serial.print(r.gapUs);
    Serial.print(F(" us  duration=")); Serial.print(r.durationUs);
    Serial.print(F(" us  preceding HTTP context: "));
    Serial.print(r.relatedHttpRoute); Serial.print(F(" / "));
    Serial.println(r.relatedHttpStatus);
  }
  Serial.println();
}

void captureBootCheckpoint(const char *name) {
  if (bootCheckpointCount >= MAX_BOOT_CHECKPOINTS) return;

  BootCheckpoint &point = bootCheckpoints[bootCheckpointCount++];
  snprintf(point.name, sizeof(point.name), "%s", name);
  point.freeHeap = ESP.getFreeHeap();
  point.minimumHeap = ESP.getMinFreeHeap();
  point.largestBlock = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
  point.internalFree = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
}

void printBootCheckpoints() {
  Serial.println();
  Serial.println(F("BOOT MEMORY CHECKPOINTS"));
  Serial.println(F("-----------------------"));
  Serial.println(F("Checkpoint             Free       Minimum   Largest   Internal"));

  for (uint8_t i = 0; i < bootCheckpointCount; i++) {
    const BootCheckpoint &p = bootCheckpoints[i];

    char line[128];
    snprintf(line, sizeof(line), "%-22s %-10lu %-9lu %-9lu %lu",
             p.name,
             (unsigned long)p.freeHeap,
             (unsigned long)p.minimumHeap,
             (unsigned long)p.largestBlock,
             (unsigned long)p.internalFree);
    Serial.println(line);
  }
  Serial.println(F("All memory values are bytes."));
  Serial.println();
}

// -----------------------------------------------------------------------------
// Fault-event infrastructure and persistent fault log
// -----------------------------------------------------------------------------

void initializeFaultSystem() {
  diagnosticPreferencesReady = diagnosticPreferences.begin("diagcfg", false);
  if (diagnosticPreferencesReady) {
    uint32_t previousBootId = diagnosticPreferences.getUInt("bootId", 0);
    faultBootId = previousBootId + 1;
    if (faultBootId == 0) faultBootId = 1;
    faultBootIdPersistent = diagnosticPreferences.putUInt("bootId", faultBootId) > 0;
    verboseLoggingEnabled = diagnosticPreferences.getBool("verbose", false);
    loopDiagnosticThresholdMs = constrain(diagnosticPreferences.getUInt("loopMs", 100), DIAG_MIN_LOOP_THRESHOLD_MS, DIAG_MAX_LOOP_THRESHOLD_MS);
    diagnosticSampleIntervalMs = constrain(diagnosticPreferences.getUInt("diagMs", DIAG_DEFAULT_SAMPLE_INTERVAL_MS), DIAG_MIN_SAMPLE_INTERVAL_MS, DIAG_MAX_SAMPLE_INTERVAL_MS);
    uint32_t savedCanFileMiB = diagnosticPreferences.getUInt("canFileMiB", CAN_LOG_DEFAULT_FILE_SIZE_MIB);
    savedCanFileMiB = constrain(savedCanFileMiB, (uint32_t)CAN_LOG_MIN_FILE_SIZE_MIB, (uint32_t)CAN_LOG_MAX_FILE_SIZE_MIB);
    canLogMaxFileSizeBytes = savedCanFileMiB * 1024UL * 1024UL;
    diagnosticPreferences.end();
  }

  if (!faultBootIdPersistent) {
    faultBootId = esp_random();
    if (faultBootId == 0) faultBootId = 1;
    addEvent("WARN", "Persistent diagnostic boot ID unavailable; using random session ID");
  }

  enqueueFaultEvent("SYSTEM", "BOOT", 0, "Power-on startup");
}

void enqueueFaultEvent(const char *subsystem, const char *eventName,
                       uint16_t code, const char *description) {
  FaultEventRecord record;
  memset(&record, 0, sizeof(record));
  record.timestampUs = (uint64_t)esp_timer_get_time();
  record.bootId = faultBootId;
  record.sequence = ++faultEventSequence;
  record.code = code;
  snprintf(record.subsystem, sizeof(record.subsystem), "%s", subsystem);
  snprintf(record.event, sizeof(record.event), "%s", eventName);
  snprintf(record.description, sizeof(record.description), "%s", description);

  faultEventHistory[faultHistoryHead] = record;
  faultHistoryHead = (faultHistoryHead + 1) % FAULT_HISTORY_SIZE;
  if (faultHistoryCount < FAULT_HISTORY_SIZE) faultHistoryCount++;

  if (faultQueueCount >= FAULT_EVENT_QUEUE_SIZE) {
    faultQueueDropCount++;
    return;
  }

  faultEventQueue[faultQueueHead] = record;
  faultQueueHead = (faultQueueHead + 1) % FAULT_EVENT_QUEUE_SIZE;
  faultQueueCount++;
}

bool isFaultActive(FaultId id) {
  return id < FAULT_ID_COUNT && activeFaults[id].active;
}

bool isSubsystemFaultActive(const char *subsystem) {
  for (uint8_t i = 0; i < FAULT_ID_COUNT; i++) {
    if (activeFaults[i].active && strcmp(activeFaults[i].subsystem, subsystem) == 0) {
      return true;
    }
  }
  return false;
}

uint8_t getActiveFaultCount() {
  uint8_t count = 0;
  for (uint8_t i = 0; i < FAULT_ID_COUNT; i++) {
    if (activeFaults[i].active) count++;
  }
  return count;
}

void setFault(FaultId id, const char *subsystem, uint16_t code, const char *description) {
  if (id >= FAULT_ID_COUNT) return;
  ActiveFault &fault = activeFaults[id];
  if (fault.active && fault.code == code &&
      strncmp(fault.description, description, sizeof(fault.description)) == 0) return;

  fault.active = true;
  fault.code = code;
  snprintf(fault.subsystem, sizeof(fault.subsystem), "%s", subsystem);
  snprintf(fault.description, sizeof(fault.description), "%s", description);
  enqueueFaultEvent(subsystem, "FAULT_ACTIVE", code, description);
  recordDiagnostic(DIAG_ID_FAULT_STATE, DIAG_TYPE_EVENT, code, id, 1);
  addEvent("ERROR", description);
}

void clearFault(FaultId id, const char *description) {
  if (id >= FAULT_ID_COUNT || !activeFaults[id].active) return;

  ActiveFault &fault = activeFaults[id];
  enqueueFaultEvent(fault.subsystem, "RECOVERED", fault.code, description);
  recordDiagnostic(DIAG_ID_FAULT_STATE, DIAG_TYPE_EVENT, fault.code, id, 0);
  addEvent("INFO", description);
  fault.active = false;
  fault.code = 0;
  fault.description[0] = '\0';
  ledTransitionPending = true;
}

bool writeCsvQuoted(File &file, const char *value) {
  if (file.print('"') == 0) return false;
  for (const char *p = value; *p; ++p) {
    if (*p == '"' && file.print('"') == 0) return false;
    if (file.write((uint8_t)*p) != 1) return false;
  }
  return file.print('"') > 0;
}

bool initializeFaultLogFile() {
  if (!sdReady) return false;

  if (!SD.exists(SD_TEST_DIRECTORY) && !SD.mkdir(SD_TEST_DIRECTORY)) return false;

  File file = SD.open(FAULT_LOG_FILE, FILE_APPEND);
  if (!file) return false;

  bool ok = true;
  if (file.size() == 0) {
    const char header[] = "timestamp_us,boot_id,event_sequence,subsystem,event,code,description";
    ok = file.println(header) == (strlen(header) + 2); // CRLF terminator
    file.flush();
  }
  file.close();
  if (ok) refreshSDUsageInformation();
  return ok;
}

bool writeFaultEvent(const FaultEventRecord &record) {
  File file = SD.open(FAULT_LOG_FILE, FILE_APPEND);
  if (!file) return false;

  char timestamp[24];
  snprintf(timestamp, sizeof(timestamp), "%llu", (unsigned long long)record.timestampUs);

  bool ok = file.print(timestamp) > 0;
  ok = ok && file.print(',') > 0;
  ok = ok && file.print(record.bootId) > 0;
  ok = ok && file.print(',') > 0;
  ok = ok && file.print(record.sequence) > 0;
  ok = ok && file.print(',') > 0;
  ok = ok && writeCsvQuoted(file, record.subsystem);
  ok = ok && file.print(',') > 0;
  ok = ok && writeCsvQuoted(file, record.event);
  ok = ok && file.print(',') > 0;
  ok = ok && file.print(record.code) > 0;
  ok = ok && file.print(',') > 0;
  ok = ok && writeCsvQuoted(file, record.description);
  size_t newlineBytes = file.println();
  ok = ok && newlineBytes > 0;
  file.flush();
  file.close();
  if (ok) refreshSDUsageInformation();
  return ok;
}

void serviceFaultLog() {
  if (!sdReady || sdOperationActive) return;
  uint32_t now = millis();
  if (nextFaultLogRetryMs != 0 && (int32_t)(now - nextFaultLogRetryMs) < 0) return;

  if (!faultLogReady) {
    if (!initializeFaultLogFile()) {
      faultLogWriteFailures++;
      nextFaultLogRetryMs = now + FAULT_LOG_RETRY_INTERVAL_MS;
      setFault(FAULT_SD_LOG, "SD", 3, "Fault history file could not be initialized or opened");
      return;
    }
    faultLogReady = true;
    nextFaultLogRetryMs = 0;
  }

  if (faultQueueCount == 0) return;

  const FaultEventRecord &record = faultEventQueue[faultQueueTail];
  if (writeFaultEvent(record)) {
    faultQueueTail = (faultQueueTail + 1) % FAULT_EVENT_QUEUE_SIZE;
    faultQueueCount--;
    faultLogWriteCount++;
    nextFaultLogRetryMs = 0;
    if (isFaultActive(FAULT_SD_LOG) && sdTestPassed) {
      clearFault(FAULT_SD_LOG, "SD fault-event file write recovered");
    }
  } else {
    faultLogWriteFailures++;
    faultLogReady = false;
    nextFaultLogRetryMs = now + FAULT_LOG_RETRY_INTERVAL_MS;
    setFault(FAULT_SD_LOG, "SD", 3, "Fault history file write failed");
  }
}

void printFaults() {
  Serial.println();
  Serial.println(F("FAULT STATUS"));
  Serial.println(F("------------"));
  Serial.print(F("Boot/session ID:      ")); Serial.println(faultBootId);
  Serial.print(F("Boot ID persistent:   ")); Serial.println(faultBootIdPersistent ? F("YES") : F("NO - RANDOM ID"));
  Serial.print(F("Active faults:        ")); Serial.println(getActiveFaultCount());

  bool anyActive = false;
  for (uint8_t i = 0; i < FAULT_ID_COUNT; i++) {
    if (!activeFaults[i].active) continue;
    anyActive = true;
    Serial.print(F("  ")); Serial.print(activeFaults[i].subsystem);
    Serial.print(F(" code ")); Serial.print(activeFaults[i].code);
    Serial.print(F(": ")); Serial.println(activeFaults[i].description);
  }
  if (!anyActive) Serial.println(F("  None"));

  Serial.print(F("Fault log:            "));
  if (faultLogReady) Serial.println(FAULT_LOG_FILE);
  else Serial.println(F("NOT READY"));
  Serial.print(F("Queued events:        ")); Serial.println(faultQueueCount);
  Serial.print(F("Queue drops:          ")); Serial.println(faultQueueDropCount);
  Serial.print(F("Events written:       ")); Serial.println(faultLogWriteCount);
  Serial.print(F("Write failures:       ")); Serial.println(faultLogWriteFailures);

  Serial.println();
  Serial.println(F("RECENT FAULT / RECOVERY EVENTS"));
  Serial.println(F("------------------------------"));
  if (!faultHistoryCount) {
    Serial.println(F("No fault events retained."));
  } else {
    uint8_t first = (faultHistoryHead + FAULT_HISTORY_SIZE - faultHistoryCount) % FAULT_HISTORY_SIZE;
    for (uint8_t i = 0; i < faultHistoryCount; i++) {
      const FaultEventRecord &r = faultEventHistory[(first + i) % FAULT_HISTORY_SIZE];
      char timestampText[24];
      snprintf(timestampText, sizeof(timestampText), "%llu", (unsigned long long)r.timestampUs);
      Serial.print(timestampText); Serial.print(F(" us  boot="));
      Serial.print(r.bootId); Serial.print(F(" seq=")); Serial.print(r.sequence);
      Serial.print(' '); Serial.print(r.subsystem); Serial.print(' ');
      Serial.print(r.event); Serial.print(F(" code=")); Serial.print(r.code);
      Serial.print(F("  ")); Serial.println(r.description);
    }
  }
  Serial.println();
}

String makeFaultsJson() {
  String json;
  json.reserve(3000);
  json = "{\"bootId\":" + String(faultBootId);
  json += ",\"bootIdPersistent\":" + String(faultBootIdPersistent ? "true" : "false");
  json += ",\"activeCount\":" + String(getActiveFaultCount());
  json += ",\"queueCount\":" + String(faultQueueCount);
  json += ",\"queueDrops\":" + String(faultQueueDropCount);
  json += ",\"logReady\":" + String(faultLogReady ? "true" : "false");
  json += ",\"logWrites\":" + String(faultLogWriteCount);
  json += ",\"logWriteFailures\":" + String(faultLogWriteFailures);
  json += ",\"ledState\":\"" + String(getLedPatternText()) + "\"";
  json += ",\"active\":[";
  bool firstActive = true;
  for (uint8_t i = 0; i < FAULT_ID_COUNT; i++) {
    if (!activeFaults[i].active) continue;
    if (!firstActive) json += ',';
    firstActive = false;
    json += "{\"subsystem\":\"" + String(activeFaults[i].subsystem) + "\"";
    json += ",\"code\":" + String(activeFaults[i].code);
    json += ",\"description\":\"" + jsonEscape(String(activeFaults[i].description)) + "\"}";
  }
  json += "],\"events\":[";
  uint8_t first = (faultHistoryHead + FAULT_HISTORY_SIZE - faultHistoryCount) % FAULT_HISTORY_SIZE;
  for (uint8_t i = 0; i < faultHistoryCount; i++) {
    const FaultEventRecord &r = faultEventHistory[(first + i) % FAULT_HISTORY_SIZE];
    if (i) json += ',';
    char timestampText[24];
    snprintf(timestampText, sizeof(timestampText), "%llu", (unsigned long long)r.timestampUs);
    json += "{\"timestampUs\":" + String(timestampText);
    json += ",\"bootId\":" + String(r.bootId);
    json += ",\"sequence\":" + String(r.sequence);
    json += ",\"subsystem\":\"" + String(r.subsystem) + "\"";
    json += ",\"event\":\"" + String(r.event) + "\"";
    json += ",\"code\":" + String(r.code);
    json += ",\"description\":\"" + jsonEscape(String(r.description)) + "\"}";
  }
  json += "]}";
  return json;
}

void handleFaults() {
  uint32_t startUs = micros();
  String json = makeFaultsJson();
  sendHttpResponse(200, "application/json", json);
  recordHttp("GET", "/api/faults", startUs, 200);
}


// -----------------------------------------------------------------------------
// Read-only SD file inspection
// -----------------------------------------------------------------------------

bool isAllowedSDPath(const String &path, bool allowDirectory) {
  if (path.length() == 0 || path.length() > 96) return false;
  if (path.indexOf("..") >= 0 || path.indexOf('\\') >= 0 || path.indexOf("//") >= 0) return false;
  if (path == "/diag") return allowDirectory;
  if (!path.startsWith("/diag/")) return false;
  // Restrict inspection to the diagnostic tree. No hidden traversal or
  // absolute-volume paths are accepted.
  return true;
}

bool isTextDiagnosticFile(const String &path) {
  String lower = path;
  lower.toLowerCase();
  return lower.endsWith(".csv") || lower.endsWith(".txt") ||
         lower.endsWith(".log") || lower.endsWith(".json");
}

void printSDDirectory(const char *path) {
  if (canLoggingActive || canLoggingStopping || canLogRotating) { Serial.println(F("[SD] File inspection paused while CAN capture is active.")); return; }
  if (!sdReady || sdOperationActive) {
    Serial.println(F("[SD] Unavailable or busy."));
    return;
  }
  String directoryPath(path);
  if (!isAllowedSDPath(directoryPath, true)) {
    Serial.println(F("[SD] Path rejected. Only /diag and its contents are accessible."));
    return;
  }
  sdOperationActive = true;
  sdFileListRequests++;
  File dir = SD.open(directoryPath.c_str());
  if (!dir || !dir.isDirectory()) {
    if (dir) dir.close();
    sdOperationActive = false;
    Serial.println(F("[SD] Directory open failed."));
    sdFileOperationFailures++;
    return;
  }
  Serial.print(F("\nSD DIRECTORY: "));
  Serial.println(directoryPath);
  File entry = dir.openNextFile();
  uint16_t count = 0;
  while (entry) {
    String name = entry.name();
    Serial.print(entry.isDirectory() ? F("DIR  ") : F("FILE "));
    Serial.print(entry.isDirectory() ? 0 : (unsigned long)entry.size());
    Serial.print(F("  "));
    Serial.println(name);
    entry.close();
    count++;
    entry = dir.openNextFile();
    if ((count % 8) == 0) yield();
  }
  dir.close();
  Serial.print(F("Entries: "));
  Serial.println(count);
  sdOperationActive = false;
}

void printSDFile(const char *path, const char *mode, uint16_t lineCount) {
  if (canLoggingActive || canLoggingStopping || canLogRotating) { Serial.println(F("[SD] File inspection paused while CAN capture is active.")); return; }
  if (!sdReady || sdOperationActive) {
    Serial.println(F("[SD] Unavailable or busy."));
    return;
  }
  String filePath(path);
  if (!isAllowedSDPath(filePath, false) || !isTextDiagnosticFile(filePath)) {
    Serial.println(F("[SD] Path rejected. Use a text file inside /diag (.csv, .txt, .log, .json)."));
    return;
  }
  sdOperationActive = true;
  uint32_t started = millis();
  File file = SD.open(filePath.c_str(), FILE_READ);
  if (!file || file.isDirectory()) {
    if (file) file.close();
    sdOperationActive = false;
    sdFileOperationFailures++;
    sdReadFailures++;
    Serial.println(F("[SD] File open failed."));
    return;
  }

  const uint32_t fileSize = file.size();
  Serial.print(F("\n--- "));
  Serial.print(filePath);
  Serial.print(F(" ("));
  Serial.print(fileSize);
  Serial.println(F(" bytes) ---"));

  if (!strcmp(mode, "tail")) {
    if (lineCount < 1) lineCount = 10;
    if (lineCount > 50) lineCount = 50;
    uint32_t starts[50];
    uint8_t found = 0;
    uint32_t pos = fileSize;
    if (pos > 0) {
      file.seek(pos - 1);
      if (file.read() == '\n') pos--;
    }
    while (pos > 0 && found < lineCount) {
      file.seek(pos - 1);
      int c = file.read();
      if (c == '\n') starts[found++] = pos;
      pos--;
    }
    if (found < lineCount && pos == 0 && found < 50) starts[found++] = 0;
    for (int i = (int)found - 1; i >= 0; --i) {
      file.seek(starts[i]);
      while (file.available()) {
        int c = file.read();
        if (c < 0) break;
        Serial.write((uint8_t)c);
        if (c == '\n') break;
      }
      if ((i % 4) == 0) yield();
    }
  } else {
    uint16_t lines = 0;
    while (file.available()) {
      int c = file.read();
      if (c < 0) break;
      Serial.write((uint8_t)c);
      if (c == '\n') {
        lines++;
        if (!strcmp(mode, "head") && lines >= lineCount) break;
      }
      if ((file.position() % 256) == 0) yield();
    }
  }
  file.close();
  sdReadOperations++;
  sdLastReadDurationMs = millis() - started;
  if (sdLastReadDurationMs > sdMaxReadDurationMs) sdMaxReadDurationMs = sdLastReadDurationMs;
  sdTotalReadDurationMs += sdLastReadDurationMs;
  Serial.println(F("\n--- END ---"));
  sdOperationActive = false;
}

void handleFileList() {
  uint32_t started = micros();
  if (canLoggingActive || canLoggingStopping || canLogRotating) { sendHttpResponse(503, "application/json", "{\"error\":\"CAN capture active; file inspection paused\"}"); recordHttp("GET", "/api/files", started, 503); return; }
  String path = server.hasArg("path") ? server.arg("path") : "/diag";
  if (!sdReady || !isAllowedSDPath(path, true)) {
    sendHttpResponse(sdReady ? 400 : 503, "application/json", "{\"error\":\"SD unavailable or path rejected\"}");
    sdFileOperationFailures++;
    recordHttp("GET", "/api/files", started, sdReady ? 400 : 503);
    return;
  }
  if (sdOperationActive) {
    sendHttpResponse(503, "application/json", "{\"error\":\"SD busy\"}");
    recordHttp("GET", "/api/files", started, 503);
    return;
  }
  sdOperationActive = true;
  sdFileListRequests++;
  String json = "{\"path\":\"" + jsonEscape(path) + "\",\"entries\":[";
  File dir = SD.open(path.c_str());
  if (!dir || !dir.isDirectory()) {
    if (dir) dir.close();
    sdOperationActive = false;
    sdFileOperationFailures++;
    sendHttpResponse(404, "application/json", "{\"error\":\"Directory not found\"}");
    recordHttp("GET", "/api/files", started, 404);
    return;
  }
  bool first = true;
  File entry = dir.openNextFile();
  while (entry) {
    if (!first) json += ',';
    first = false;
    String name = entry.name();
    json += "{\"name\":\"" + jsonEscape(name) + "\",\"directory\":" + String(entry.isDirectory() ? "true" : "false");
    json += ",\"size\":" + String(entry.isDirectory() ? 0 : entry.size()) + "}";
    entry.close();
    entry = dir.openNextFile();
    if (json.length() > 5000) break;
  }
  dir.close();
  json += "]}";
  sdOperationActive = false;
  sendHttpResponse(200, "application/json", json);
  recordHttp("GET", "/api/files", started, 200);
}

void handleFileDelete() {
  uint32_t started = micros();
  if (canLoggingActive || canLoggingStopping || canLogRotating || canLogFileOpen) {
    sendHttpResponse(409, "application/json", "{\"error\":\"Stop and fully finalize CAN capture before deleting SD files.\"}");
    recordHttp("POST", "/api/file/delete", started, 409);
    return;
  }
  if (!sdReady || sdOperationActive) {
    sendHttpResponse(503, "application/json", "{\"error\":\"SD unavailable or busy.\"}");
    recordHttp("POST", "/api/file/delete", started, 503);
    return;
  }

  String path = server.arg("path");
  // Deletion is deliberately limited to a single direct child of /diag.
  // This excludes traversal, nested paths, directories, and volume-wide erase.
  if (!path.startsWith("/diag/") || path.length() <= 6 ||
      path.indexOf("..") >= 0 || path.indexOf('\\') >= 0 ||
      path.substring(6).indexOf('/') >= 0) {
    sendHttpResponse(400, "application/json", "{\"error\":\"Only files directly inside /diag can be deleted.\"}");
    sdFileOperationFailures++;
    recordHttp("POST", "/api/file/delete", started, 400);
    return;
  }
  sdOperationActive = true;
  File target = SD.open(path.c_str(), FILE_READ);
  if (!target || target.isDirectory()) {
    if (target) target.close();
    sdOperationActive = false;
    sendHttpResponse(404, "application/json", "{\"error\":\"File not found or target is a directory.\"}");
    recordHttp("POST", "/api/file/delete", started, 404);
    return;
  }
  target.close();
  bool removed = SD.remove(path.c_str());
  sdOperationActive = false;
  if (!removed) sdFileOperationFailures++;
  sendHttpResponse(removed ? 200 : 500, "application/json",
                   removed ? "{\"ok\":true}" : "{\"error\":\"SD card could not delete the file.\"}");
  if (removed) refreshSDUsageInformation();
  recordHttp("POST", "/api/file/delete", started, removed ? 200 : 500);
}

void handleFileView() {
  uint32_t started = micros();
  if (canLoggingActive || canLoggingStopping || canLogRotating) { sendHttpResponse(503, "text/plain", "CAN capture active; file inspection paused"); recordHttp("GET", "/api/file", started, 503); return; }
  String path = server.arg("path");
  if (!sdReady || !isAllowedSDPath(path, false) || !isTextDiagnosticFile(path) || sdOperationActive) {
    int code = !sdReady ? 503 : (sdOperationActive ? 503 : 400);
    sendHttpResponse(code, "text/plain", "SD unavailable, busy, or path rejected");
    sdFileOperationFailures++;
    recordHttp("GET", "/api/file", started, code);
    return;
  }
  sdOperationActive = true;
  File file = SD.open(path.c_str(), FILE_READ);
  if (!file || file.isDirectory()) {
    if (file) file.close();
    sdOperationActive = false;
    sdFileOperationFailures++;
    sendHttpResponse(404, "text/plain", "File not found");
    recordHttp("GET", "/api/file", started, 404);
    return;
  }
  sdFileReadRequests++;
  server.sendHeader("Cache-Control", "no-store");
  String filename = path.substring(path.lastIndexOf('/') + 1);
  filename.replace("\"", "_"); filename.replace("\r", "_"); filename.replace("\n", "_");
  server.sendHeader("Content-Disposition", "inline; filename=\"" + filename + "\"");
  size_t expected = file.size();
  bool transferOk = streamFileCooperatively(file, "text/plain; charset=utf-8", expected);
  file.close();
  sdOperationActive = false;
  if (!transferOk) sdFileOperationFailures++;
  recordHttp("GET", "/api/file", started, transferOk ? 200 : 500);
}

void handleFileDownload() {
  uint32_t started = micros();
  if (canLoggingActive || canLoggingStopping || canLogRotating) { sendHttpResponse(503, "text/plain", "CAN capture active; file inspection paused"); recordHttp("GET", "/download", started, 503); return; }
  String path = server.arg("path");
  if (!sdReady || !isAllowedSDPath(path, false) || sdOperationActive) {
    int code = !sdReady ? 503 : (sdOperationActive ? 503 : 400);
    sendHttpResponse(code, "text/plain", "SD unavailable, busy, or path rejected");
    sdFileOperationFailures++;
    recordHttp("GET", "/download", started, code);
    return;
  }
  sdOperationActive = true;
  File file = SD.open(path.c_str(), FILE_READ);
  if (!file || file.isDirectory()) {
    if (file) file.close();
    sdOperationActive = false;
    sdFileOperationFailures++;
    sendHttpResponse(404, "text/plain", "File not found");
    recordHttp("GET", "/download", started, 404);
    return;
  }
  String filename = path.substring(path.lastIndexOf('/') + 1);
  filename.replace("\"", "_"); filename.replace("\r", "_"); filename.replace("\n", "_");
  sdFileDownloadRequests++;
  server.sendHeader("Cache-Control", "no-store");
  server.sendHeader("Content-Disposition", "attachment; filename=\"" + filename + "\"");
  size_t expected = file.size();
  // Protect the ESP32 from attempting browser downloads of legacy oversized
  // binary captures created before the per-capture limit was introduced.
  if (path.endsWith(".BIN") && expected > CAN_LOG_MAX_DOWNLOAD_BYTES) {
    file.close();
    sdOperationActive = false;
    sdFileOperationFailures++;
    sendHttpResponse(413, "text/plain",
                     "Binary CAN capture exceeds the 64 MiB web-download safety limit. "
                     "Remove the SD card and copy this legacy file with a card reader.");
    recordHttp("GET", "/download", started, 413);
    return;
  }
  bool transferOk = streamFileCooperatively(file, "application/octet-stream", expected);
  file.close();
  sdOperationActive = false;
  if (!transferOk) sdFileOperationFailures++;
  recordHttp("GET", "/download", started, transferOk ? 200 : 500);
}

void flushPendingFaultEvents(uint32_t timeoutMs) {
  uint32_t started = millis();
  while (sdReady && faultQueueCount > 0 && millis() - started < timeoutMs) {
    uint8_t before = faultQueueCount;
    serviceFaultLog();
    if (faultQueueCount == before && !faultLogReady) break;
    delay(1);
  }
}

bool finalizeCaptureForReset(uint32_t timeoutMs) {
  if (!canLogFileOpen) return true;

  Serial.println(F("[SYSTEM] Finalizing active CAN capture before reset..."));
  stopCANLogging(false);
  uint32_t startedMs = millis();
  while (canLogFileOpen && (uint32_t)(millis() - startedMs) < timeoutMs) {
    serviceCANLogger();
    if (canLogFileOpen) vTaskDelay(pdMS_TO_TICKS(1));
  }

  if (canLogFileOpen) {
    Serial.println(F("[SYSTEM] Reset aborted: CAN capture did not finalize before timeout."));
    addEvent("ERROR", "Software reset aborted because CAN capture finalization timed out");
    return false;
  }

  Serial.println(F("[SYSTEM] Active CAN capture finalized."));
  return true;
}

void requestSoftwareReset(const char *source) {
  Serial.print(F("[SYSTEM] Software reset requested through "));
  Serial.println(source);
  if (!finalizeCaptureForReset()) return;
  addEvent("WARN", "Software reset requested");
  flushPendingFaultEvents(1000);
  Serial.flush();
  delay(250);
  ESP.restart();
}

void handleResetRequest() {
  uint32_t started = micros();
  server.sendHeader("Cache-Control", "no-store");
  if (!finalizeCaptureForReset()) {
    server.send(503, "text/plain", "Restart aborted: CAN capture could not be finalized");
    recordHttp("POST", "/api/reset", started, 503);
    return;
  }
  server.send(202, "text/plain", "Software restart requested");
  recordHttp("POST", "/api/reset", started, 202);
  flushPendingFaultEvents(1000);
  delay(250);
  ESP.restart();
}

// -----------------------------------------------------------------------------
// Native ESP32 TWAI controller: fixed 250 kbit/s, listen-only
// -----------------------------------------------------------------------------

const char *getCANStateText() {
  return canStateText.c_str();
}

void initializeCANController() {
  canInitAttempts++;
  canStateText = "INITIALIZING";
  canInitialized = false;
  canRecoveryRequested = false;

  twai_general_config_t general = TWAI_GENERAL_CONFIG_DEFAULT(
      (gpio_num_t)CAN_TX_PIN, (gpio_num_t)CAN_RX_PIN, TWAI_MODE_LISTEN_ONLY);
  // A 64-message driver queue provides burst tolerance. A dedicated task at
  // priority 3 drains it independently of synchronous WebServer handlers.
  general.rx_queue_len = CAN_RX_DRIVER_QUEUE_LENGTH;
  general.tx_queue_len = 0;
  general.alerts_enabled = TWAI_ALERT_RX_QUEUE_FULL | TWAI_ALERT_BUS_OFF |
                           TWAI_ALERT_RECOVERY_IN_PROGRESS | TWAI_ALERT_BUS_RECOVERED |
                           TWAI_ALERT_BUS_ERROR | TWAI_ALERT_ARB_LOST |
                           TWAI_ALERT_TX_SUCCESS | TWAI_ALERT_TX_FAILED;
  twai_timing_config_t timing = TWAI_TIMING_CONFIG_250KBITS();
  twai_filter_config_t filter = TWAI_FILTER_CONFIG_ACCEPT_ALL();

  esp_err_t result = twai_driver_install(&general, &timing, &filter);
  if (result != ESP_OK) {
    canInitFailures++;
    canLastError = (uint32_t)result;
    canStateText = "INSTALL FAILED";
    setFault(FAULT_CAN_DRIVER, "CAN", 1, "TWAI driver installation failed");
    Serial.printf("[CAN] TWAI driver install failed: 0x%X\n", (unsigned)result);
    return;
  }
  canDriverInstalled = true;

  result = twai_start();
  if (result != ESP_OK) {
    canInitFailures++;
    canLastError = (uint32_t)result;
    canStateText = "START FAILED";
    setFault(FAULT_CAN_DRIVER, "CAN", 2, "TWAI controller failed to start");
    Serial.printf("[CAN] TWAI start failed: 0x%X\n", (unsigned)result);
    twai_driver_uninstall();
    canDriverInstalled = false;
    return;
  }

  canInitialized = true;
  canLogQueue = xQueueCreate(CAN_LOG_QUEUE_LENGTH, sizeof(CanLogRecord));
  obdRxQueue = xQueueCreate(64, sizeof(CanFrameRecord));
  if (!canLogQueue) {
    Serial.println(F("[CAN LOG] ERROR: could not allocate bounded logging queue; CAN reception will continue without SD logging."));
    addEvent("ERROR", "CAN logging queue allocation failed");
  }

  BaseType_t taskResult = xTaskCreatePinnedToCore(
      canReceiveTask, "can_rx", CAN_RX_TASK_STACK_BYTES, nullptr,
      CAN_RX_TASK_PRIORITY, &canRxTaskHandle, CAN_RX_TASK_CORE);
  if (taskResult != pdPASS) {
    canRxTaskStarted = false;
    canStateText = "RX TASK FAILED";
    setFault(FAULT_CAN_DRIVER, "CAN", 8,
             "CAN receive task could not be created; frames are not being acquired");
    Serial.println(F("[CAN] ERROR: receive task creation failed."));
    return;
  }

  canRxTaskStarted = true;
  canStateText = canTxModeConfigured ? (canTxConfiguredNoAck ? "RUNNING - TX NO-ACK" : "RUNNING - TX NORMAL") : "RUNNING - LISTEN ONLY";
  clearFault(FAULT_CAN_DRIVER, "TWAI controller and receive task initialized successfully");
  addEvent("INFO", "TWAI running at 250 kbit/s in listen-only mode; CAN receive task active");
  Serial.println(F("[CAN] TWAI initialized: 250 kbit/s, LISTEN-ONLY."));
  Serial.print(F("[CAN] RX GPIO")); Serial.print(CAN_RX_PIN);
  Serial.print(F("; TX GPIO")); Serial.println(CAN_TX_PIN);
  Serial.print(F("[CAN] RX task: priority ")); Serial.print(CAN_RX_TASK_PRIORITY);
  Serial.print(F(", core ")); Serial.print(CAN_RX_TASK_CORE);
  Serial.print(F(", driver queue ")); Serial.println(CAN_RX_DRIVER_QUEUE_LENGTH);
}

// Runs independently of loop()/WebServer. The bounded ring is diagnostic
// history only: overwriting an old history entry does not mean a CAN frame was
// lost from acquisition. Driver-reported missed/overrun counters are separate.
void canReceiveTask(void *parameter) {
  (void)parameter;
  portENTER_CRITICAL(&canMux);
  canRxTaskRunning = true;
  portEXIT_CRITICAL(&canMux);

  uint8_t framesSinceYield = 0;
  for (;;) {
    if (canRxPauseRequested) {
      portENTER_CRITICAL(&canMux);
      canRxPaused = true;
      portEXIT_CRITICAL(&canMux);
      while (canRxPauseRequested) vTaskDelay(pdMS_TO_TICKS(1));
      portENTER_CRITICAL(&canMux);
      canRxPaused = false;
      portEXIT_CRITICAL(&canMux);
      continue;
    }
    twai_message_t message;
    esp_err_t result = twai_receive(&message, pdMS_TO_TICKS(20));
    if (result == ESP_OK) {
      CanFrameRecord record = {};
      record.timestampUs = (uint64_t)esp_timer_get_time();
      record.identifier = message.identifier;
      record.dataLengthCode = message.data_length_code > 8 ? 8 : message.data_length_code;
      record.extended = message.extd;
      record.remote = message.rtr;
      if (!record.remote) {
        for (uint8_t i = 0; i < record.dataLengthCode; i++) {
          record.data[i] = message.data[i];
        }
      }

      portENTER_CRITICAL(&canMux);
      if (canTxEchoPending && canTxSelfReception &&
          record.timestampUs >= canTxEchoTimestampUs &&
          record.timestampUs - canTxEchoTimestampUs <= 20000ULL &&
          record.identifier == canTxEchoIdentifier &&
          record.extended == canTxEchoExtended &&
          record.dataLengthCode == canTxEchoDlc &&
          (record.remote || memcmp(record.data, canTxEchoData, record.dataLengthCode) == 0)) {
        record.selfReceived = true;
        canTxEchoPending = false;
        canSelfReceivedCount++;
      }
      canFramesReceived++;
      if (record.extended) canExtendedFrames++;
      else canStandardFrames++;
      if (record.remote) canRemoteFrames++;
      if (canFrameHistoryCount == CAN_FRAME_HISTORY_SIZE) {
        canHistoryOverwrites++;
      } else {
        canFrameHistoryCount++;
      }
      canFrameHistory[canFrameHistoryHead] = record;
      canFrameHistoryHead = (canFrameHistoryHead + 1) % CAN_FRAME_HISTORY_SIZE;
      canLastFrameTimestampUs = record.timestampUs;
      bool obdQueueSnapshot = obdEnabled;
      bool loggingSnapshot = canLoggingActive && !record.selfReceived;
      if (loggingSnapshot) canLogEnqueueInFlight++;
      portEXIT_CRITICAL(&canMux);

      // FreeRTOS queue operations must stay outside the CAN spinlock. Keep
      // this optional OBD copy off the high-rate receive path unless enabled.
      if (obdQueueSnapshot && obdRxQueue) xQueueSend(obdRxQueue, &record, 0);

      if (loggingSnapshot && canLogQueue) {
        CanLogRecord diskRecord = {};
        diskRecord.timestampUs = record.timestampUs;
        diskRecord.identifier = record.identifier;
        diskRecord.flags = (record.extended ? 0x01 : 0) | (record.remote ? 0x02 : 0);
        diskRecord.dlc = record.dataLengthCode;
        memcpy(diskRecord.data, record.data, sizeof(diskRecord.data));
        if (xQueueSend(canLogQueue, &diskRecord, 0) == pdTRUE) {
          canLogFramesQueued++;
          UBaseType_t waiting = uxQueueMessagesWaiting(canLogQueue);
          if (waiting > canLogQueueHighWater) canLogQueueHighWater = waiting;
        } else {
          canLogQueueDrops++;
        }
        portENTER_CRITICAL(&canMux);
        if (canLogEnqueueInFlight > 0) canLogEnqueueInFlight--;
        portEXIT_CRITICAL(&canMux);
      }

      // Under a continuously busy bus, periodically let the lower-priority
      // Arduino loop task run for one tick (HTTP, Wi-Fi, diagnostics).
      framesSinceYield++;
      if (framesSinceYield >= 16) {
        framesSinceYield = 0;
        vTaskDelay(1);
      }
    } else if (result != ESP_ERR_TIMEOUT) {
      portENTER_CRITICAL(&canMux);
      canReceiveErrors++;
      canLastError = (uint32_t)result;
      portEXIT_CRITICAL(&canMux);
      vTaskDelay(pdMS_TO_TICKS(1));
    }
  }
}

// -----------------------------------------------------------------------------
// V18 CAN transmit control
// -----------------------------------------------------------------------------

bool reconfigureTWAI(twai_mode_t mode) { return reconfigureTWAI(mode, canCurrentBitrate); }

bool reconfigureTWAI(twai_mode_t mode, uint32_t bitrate) {
  canReconfiguring = true;
  canRxPauseRequested = true;
  uint32_t waitStart = millis();
  while (!canRxPaused && (uint32_t)(millis() - waitStart) < 250) vTaskDelay(1);
  if (!canRxPaused) {
    canRxPauseRequested = false;
    canReconfiguring = false;
    canTxLastError = (uint32_t)ESP_ERR_TIMEOUT;
    canTxFailureLatched = true;
    snprintf(canTxState, sizeof(canTxState), "RX PAUSE TIMEOUT");
    return false;
  }

  if (canDriverInstalled) {
    twai_stop();
    esp_err_t uninstallResult = twai_driver_uninstall();
    if (uninstallResult != ESP_OK) {
      canRxPauseRequested = false;
      canReconfiguring = false;
      canTxLastError = (uint32_t)uninstallResult;
      canTxFailureLatched = true;
      snprintf(canTxState, sizeof(canTxState), "DRIVER STOP ERROR");
      return false;
    }
    canDriverInstalled = false;
  }

  twai_general_config_t general = TWAI_GENERAL_CONFIG_DEFAULT(
      (gpio_num_t)CAN_TX_PIN, (gpio_num_t)CAN_RX_PIN, mode);
  general.rx_queue_len = CAN_RX_DRIVER_QUEUE_LENGTH;
  general.tx_queue_len = (mode == TWAI_MODE_LISTEN_ONLY) ? 0 : 8;
  general.alerts_enabled = TWAI_ALERT_RX_QUEUE_FULL | TWAI_ALERT_BUS_OFF |
      TWAI_ALERT_RECOVERY_IN_PROGRESS | TWAI_ALERT_BUS_RECOVERED |
      TWAI_ALERT_BUS_ERROR | TWAI_ALERT_ARB_LOST |
      TWAI_ALERT_TX_SUCCESS | TWAI_ALERT_TX_FAILED;
  twai_timing_config_t timing;
  if (bitrate == 500000) timing = (twai_timing_config_t)TWAI_TIMING_CONFIG_500KBITS();
  else timing = (twai_timing_config_t)TWAI_TIMING_CONFIG_250KBITS();
  twai_filter_config_t filter = TWAI_FILTER_CONFIG_ACCEPT_ALL();
  esp_err_t result = twai_driver_install(&general, &timing, &filter);
  if (result == ESP_OK) {
    canDriverInstalled = true;
    result = twai_start();
  }
  if (result != ESP_OK) {
    canTxLastError = (uint32_t)result;
    if (canDriverInstalled) {
      twai_driver_uninstall();
      canDriverInstalled = false;
    }
    // Best-effort recovery to passive receive mode if requested mode fails.
    twai_general_config_t fallback = TWAI_GENERAL_CONFIG_DEFAULT(
        (gpio_num_t)CAN_TX_PIN, (gpio_num_t)CAN_RX_PIN, TWAI_MODE_LISTEN_ONLY);
    fallback.rx_queue_len = CAN_RX_DRIVER_QUEUE_LENGTH;
    fallback.tx_queue_len = 0;
    fallback.alerts_enabled = TWAI_ALERT_RX_QUEUE_FULL | TWAI_ALERT_BUS_OFF |
        TWAI_ALERT_RECOVERY_IN_PROGRESS | TWAI_ALERT_BUS_RECOVERED |
        TWAI_ALERT_BUS_ERROR | TWAI_ALERT_ARB_LOST;
    if (twai_driver_install(&fallback, &timing, &filter) == ESP_OK) {
      canDriverInstalled = true;
      if (twai_start() == ESP_OK) {
        canTxModeConfigured = false;
        canInitialized = true;
        canCurrentBitrate = bitrate;
      }
    }
    canRxPauseRequested = false;
    canReconfiguring = false;
    canTxFailureLatched = true;
    snprintf(canTxState, sizeof(canTxState), "MODE CHANGE ERROR");
    return false;
  }

  canTxModeConfigured = (mode != TWAI_MODE_LISTEN_ONLY);
  canCurrentBitrate = bitrate;
  canTxConfiguredNoAck = (mode == TWAI_MODE_NO_ACK);
  canInitialized = true;
  canRecoveryRequested = false;
  canBusOffLatched = false;
  canTxModeChanges++;
  canRxPauseRequested = false;
  canReconfiguring = false;
  if (mode == TWAI_MODE_LISTEN_ONLY) clearCANTxEchoExpectation();
  addEvent("WARN", "CAN RX task paused for TWAI mode change; a brief receive gap is possible");
  addEvent("INFO", mode == TWAI_MODE_LISTEN_ONLY ?
      "TWAI returned to listen-only mode" :
      (mode == TWAI_MODE_NO_ACK ? "TWAI entered no-ACK transmit test mode" :
                                  "TWAI entered normal transmit mode"));
  return true;
}

void enqueueCANTxLogRecord() {
  CanLogRecord record = {};
  record.timestampUs = canTxLastSuccessUs;
  record.identifier = canTxIdentifier;
  record.flags = (canTxExtended ? 0x01 : 0) | 0x04;
  record.dlc = canTxDlc;
  memcpy(record.data, canTxData, sizeof(record.data));
  CanFrameRecord history = {};
  history.timestampUs = canTxLastSuccessUs;
  history.identifier = canTxIdentifier;
  history.dataLengthCode = canTxDlc;
  history.extended = canTxExtended;
  history.transmitted = true;
  memcpy(history.data, canTxData, sizeof(history.data));
  portENTER_CRITICAL(&canMux);
  canFramesTransmitted++;
  if (canFrameHistoryCount == CAN_FRAME_HISTORY_SIZE) canHistoryOverwrites++;
  else canFrameHistoryCount++;
  canFrameHistory[canFrameHistoryHead] = history;
  canFrameHistoryHead = (canFrameHistoryHead + 1) % CAN_FRAME_HISTORY_SIZE;
  portEXIT_CRITICAL(&canMux);
  if (canLoggingActive && canLogQueue && xQueueSend(canLogQueue, &record, 0) == pdTRUE) {
    canLogFramesQueued++;
    UBaseType_t waiting = uxQueueMessagesWaiting(canLogQueue);
    if (waiting > canLogQueueHighWater) canLogQueueHighWater = waiting;
  } else if (canLoggingActive && canLogQueue) {
    canLogQueueDrops++;
  }
}

void clearCANTxEchoExpectation() {
  portENTER_CRITICAL(&canMux);
  canTxEchoPending = false;
  portEXIT_CRITICAL(&canMux);
}

void serviceCANTx() {
  if (canReconfiguring) return;
  // Alerts are drained on every main-loop pass, not at the 100 ms status-poll
  // interval, so configured cyclic rates are not accidentally limited to 10 Hz.
  uint32_t alerts = 0;
  if (canDriverInstalled && twai_read_alerts(&alerts, 0) == ESP_OK) {
    if (alerts & TWAI_ALERT_RX_QUEUE_FULL) {
      portENTER_CRITICAL(&canMux);
      canRxQueueFullCount++;
      portEXIT_CRITICAL(&canMux);
    }
    if ((alerts & TWAI_ALERT_TX_SUCCESS) && canTxPending) {
      canTxPending = false;
      canTxSucceeded++;
      canTxLastSuccessUs = (uint64_t)esp_timer_get_time();
      enqueueCANTxLogRecord();
      if (!canTxCyclic) {
        canTxActive = false;
        canTxStopRequested = true;
      } else if (canTxActive) {
        canTxNextDueUs = canTxLastSuccessUs + canTxIntervalUs;
      }
    }
    if ((alerts & TWAI_ALERT_TX_FAILED) && canTxPending) {
      canTxPending = false;
      clearCANTxEchoExpectation();
      canTxFailed++;
      canTxLastError = (uint32_t)ESP_FAIL;
      canTxFailureLatched = true;
      snprintf(canTxState, sizeof(canTxState), "TX FAILED");
      canTxActive = false;
      canTxStopRequested = true;
      addEvent("ERROR", "CAN transmission failed; cyclic transmission stopped");
    }
  }
  if (canTxPending && (uint32_t)(millis() - canTxPendingSinceMs) > 500) {
    // A normal-mode frame without an external ACK can remain queued for retry.
    // Bound the wait so STOP remains effective and a failed test is visible.
    canTxPending = false;
    clearCANTxEchoExpectation();
    canTxFailed++;
    canTxLastError = (uint32_t)ESP_ERR_TIMEOUT;
    canTxFailureLatched = true;
    canTxActive = false;
    canTxStopRequested = true;
    snprintf(canTxState, sizeof(canTxState), "ACK/TX TIMEOUT");
    addEvent("WARN", "CAN TX timed out waiting for successful completion; transmission stopped");
  }
  if (!canTxActive && !canTxStopRequested && !canTxModeConfigured) return;

  if (canTxActive && !canTxModeConfigured) {
    snprintf(canTxState, sizeof(canTxState), "SWITCHING MODE");
    if (!reconfigureTWAI(canTxNoAck ? TWAI_MODE_NO_ACK : TWAI_MODE_NORMAL)) {
      canTxActive = false;
      canTxStopRequested = true;
      return;
    }
    canTxNextDueUs = (uint64_t)esp_timer_get_time();
    snprintf(canTxState, sizeof(canTxState), "TRANSMITTING");
  }

  if (canTxStopRequested && canRecoveryRequested) return;
  if (canTxStopRequested && !canTxPending) {
    canTxStopRequested = false;
    if (canTxModeConfigured) {
      snprintf(canTxState, sizeof(canTxState), "RETURNING TO LISTEN");
      if (reconfigureTWAI(TWAI_MODE_LISTEN_ONLY)) {
        if (!canTxFailureLatched) snprintf(canTxState, sizeof(canTxState), "STOPPED");
      } else {
        snprintf(canTxState, sizeof(canTxState), "STOP ERROR");
      }
    } else if (!canTxFailureLatched) {
      snprintf(canTxState, sizeof(canTxState), "STOPPED");
    }
    return;
  }

  if (!canTxActive || canTxPending || !canTxModeConfigured) return;
  uint64_t nowUs = (uint64_t)esp_timer_get_time();
  if ((int64_t)(nowUs - canTxNextDueUs) < 0) return;

  twai_message_t message = {};
  message.identifier = canTxIdentifier;
  message.extd = canTxExtended ? 1 : 0;
  message.rtr = 0;
  message.data_length_code = canTxDlc;
  message.self = canTxSelfReception ? 1 : 0;
  memcpy(message.data, canTxData, sizeof(message.data));
  if (canTxSelfReception) {
    portENTER_CRITICAL(&canMux);
    canTxEchoPending = true;
    canTxEchoTimestampUs = nowUs;
    canTxEchoIdentifier = canTxIdentifier;
    canTxEchoDlc = canTxDlc;
    canTxEchoExtended = canTxExtended;
    memcpy(canTxEchoData, canTxData, sizeof(canTxEchoData));
    portEXIT_CRITICAL(&canMux);
  }
  esp_err_t result = twai_transmit(&message, 0);
  if (result == ESP_OK) {
    canTxPending = true;
    canTxPendingSinceMs = millis();
    canTxSubmitted++;
    canTxLastDurationUs = (uint32_t)((uint64_t)esp_timer_get_time() - nowUs);
  } else if (result == ESP_ERR_TIMEOUT) {
    if (canTxSelfReception) clearCANTxEchoExpectation();
    canTxBusy++;
    canTxNextDueUs = nowUs + 1000;
  } else {
    if (canTxSelfReception) clearCANTxEchoExpectation();
    canTxLastError = (uint32_t)result;
    canTxFailed++;
    canTxFailureLatched = true;
    canTxActive = false;
    canTxStopRequested = true;
    snprintf(canTxState, sizeof(canTxState), "QUEUE ERROR");
    addEvent("ERROR", "TWAI rejected CAN transmit request");
  }
}

String makeCANTxJson() {
  String json = "{\"active\":" + String(canTxActive ? "true" : "false");
  json += ",\"state\":\"" + String(canTxState) + "\"";
  json += ",\"mode\":\"" + String(canTxModeConfigured ? (canTxConfiguredNoAck ? "NO_ACK_TEST" : "NORMAL") : "LISTEN_ONLY") + "\"";
  json += ",\"pending\":" + String(canTxPending ? "true" : "false");
  json += ",\"id\":" + String(canTxIdentifier);
  json += ",\"extended\":" + String(canTxExtended ? "true" : "false");
  json += ",\"dlc\":" + String(canTxDlc);
  json += ",\"rateHz\":" + String(canTxRateHz);
  json += ",\"cyclic\":" + String(canTxCyclic ? "true" : "false");
  json += ",\"selfReception\":" + String(canTxSelfReception ? "true" : "false");
  json += ",\"noAck\":" + String(canTxNoAck ? "true" : "false");
  json += ",\"submitted\":" + String(canTxSubmitted);
  json += ",\"succeeded\":" + String(canTxSucceeded);
  json += ",\"failed\":" + String(canTxFailed);
  json += ",\"busy\":" + String(canTxBusy);
  json += ",\"lastError\":" + String(canTxLastError);
  json += ",\"modeChanges\":" + String(canTxModeChanges) + "}";
  return json;
}

void handleCANTxStatus() {
  uint32_t started = micros();
  sendHttpResponse(200, "application/json", makeCANTxJson());
  recordHttp("GET", "/api/tx", started, 200);
}

void handleCANTxStart() {
  uint32_t started = micros();
  bool valid = canInitialized && canRxTaskStarted && !obdEnabled && !obdStartRequested && !canTxActive &&
      !canTxPending && !canTxModeConfigured && !canLoggingStopping && !canLogRotating;
  String idText = server.arg("id");
  char *idEnd = nullptr;
  unsigned long parsedId = strtoul(idText.c_str(), &idEnd, 0);
  uint32_t id = (uint32_t)parsedId;
  String extendedText = server.arg("extended");
  String dlcText = server.arg("dlc");
  String rateText = server.arg("rate");
  String cyclicText = server.arg("cyclic");
  String selfText = server.arg("self");
  String noAckText = server.arg("noAck");
  char *dlcEnd = nullptr;
  char *rateEnd = nullptr;
  unsigned long parsedDlc = strtoul(dlcText.c_str(), &dlcEnd, 10);
  unsigned long parsedRate = strtoul(rateText.c_str(), &rateEnd, 10);
  bool extended = extendedText == "1";
  uint32_t dlc = (uint32_t)parsedDlc;
  uint32_t rate = (uint32_t)parsedRate;
  bool cyclic = cyclicText == "1";
  bool self = selfText == "1";
  bool noAck = noAckText == "1";
  uint32_t maxId = extended ? 0x1FFFFFFFUL : 0x7FFUL;
  if (!idText.length() || idEnd == idText.c_str() || *idEnd != '\0' ||
      parsedId > maxId || (extendedText != "0" && extendedText != "1") ||
      !dlcText.length() || dlcEnd == dlcText.c_str() || *dlcEnd != '\0' || dlc > 8 ||
      !rateText.length() || rateEnd == rateText.c_str() || *rateEnd != '\0' || rate < 1 || rate > 1000 ||
      (cyclicText != "0" && cyclicText != "1") ||
      (selfText != "0" && selfText != "1") ||
      (noAckText != "0" && noAckText != "1")) valid = false;
  uint8_t bytes[8] = {0};
  for (uint8_t i = 0; i < 8; ++i) {
    String key = "b" + String(i);
    String value = server.arg(key);
    char *end = nullptr;
    unsigned long parsed = strtoul(value.c_str(), &end, 10);
    if (!value.length() || end == value.c_str() || *end != '\0' || parsed > 255) valid = false;
    bytes[i] = (uint8_t)parsed;
  }
  if (valid) {
    canTxIdentifier = id;
    canTxExtended = extended;
    canTxDlc = (uint8_t)dlc;
    memcpy(canTxData, bytes, sizeof(bytes));
    canTxRateHz = rate;
    canTxIntervalUs = 1000000UL / rate;
    canTxCyclic = cyclic;
    canTxSelfReception = self;
    canTxNoAck = noAck;
    canTxPending = false;
    canTxStopRequested = false;
    canTxSubmitted = canTxSucceeded = canTxFailed = canTxBusy = 0;
    canTxLastError = 0;
    canTxFailureLatched = false;
    clearCANTxEchoExpectation();
    canTxActive = true;
    snprintf(canTxState, sizeof(canTxState), "START REQUESTED");
    addEvent("WARN", noAck ? "CAN TX started in no-ACK bench-test mode" : "CAN TX started in normal ACK-required mode");
  }
  String response = valid ? makeCANTxJson() : String("{\"error\":\"Invalid TX configuration, CAN unavailable, or another TX is active\"}");
  sendHttpResponse(valid ? 202 : 409, "application/json", response);
  recordHttp("POST", "/api/tx/start", started, valid ? 202 : 409);
}

void handleCANTxStop() {
  uint32_t started = micros();
  bool accepted = canTxActive || canTxPending || canTxModeConfigured;
  canTxActive = false;
  canTxStopRequested = accepted;
  if (!accepted) snprintf(canTxState, sizeof(canTxState), "STOPPED");
  sendHttpResponse(accepted ? 202 : 200, "application/json", makeCANTxJson());
  recordHttp("POST", "/api/tx/stop", started, accepted ? 202 : 200);
}

// -----------------------------------------------------------------------------
// OBD-II over ISO-TP. Requests share the existing serialized TX controller;
// responses are consumed from the copy made by the dedicated CAN RX task.
static const uint8_t OBD_POLL_PIDS[] = {0x01,0x03,0x04,0x05,0x06,0x07,0x08,0x09,0x0A,0x0B,0x0C,0x0D,0x0E,0x0F,0x10,0x11,0x1F,0x21,0x2F,0x33,0x42,0x46,0x49,0x4C,0x5C};
static const char *obdPidNames[] = {"Monitor status","Fuel system status","Calculated engine load","Coolant temperature","Short fuel trim bank 1","Long fuel trim bank 1","Short fuel trim bank 2","Long fuel trim bank 2","Fuel pressure","Intake manifold pressure","Engine RPM","Vehicle speed","Timing advance","Intake air temperature","MAF air flow","Throttle position","Run time since start","Distance with MIL on","Fuel level","Barometric pressure","Control module voltage","Ambient air temperature","Accelerator pedal position","Commanded throttle actuator","Engine oil temperature"};
uint8_t obdPollIndex = 0;
bool obdFlowControlNeeded = false;

void obdTransmit(uint32_t id, const uint8_t *data, uint8_t length) {
  if (canTxActive || canTxPending || canTxStopRequested || canTxModeConfigured) return;
  canTxIdentifier=id; canTxExtended=false; canTxDlc=8; canTxSelfReception=false;
  canTxNoAck=false; canTxCyclic=false; canTxIntervalUs=1000000;
  memset(canTxData,0x55,sizeof(canTxData));
  memcpy(canTxData,data,length>8?8:length);
  canTxActive=true; canTxStopRequested=false; canTxFailureLatched=false;
  snprintf(canTxState,sizeof(canTxState),"OBD REQUEST");
  canTxNextDueUs=(uint64_t)esp_timer_get_time();
}

void obdSendRequest(uint8_t service, uint8_t pid) {
  uint8_t data[8]={0x02,service,pid,0,0,0,0,0};
  if(service!=1){data[0]=1;data[2]=0;}
  obdService=service; obdPid=pid; obdResponseId=0x7E8;
  obdRespLength=obdRespExpected=0; obdFrameComplete=false; obdFlowControlNeeded=false;
  obdTransmit(0x7DF,data,8); obdRequestPending=true;
  snprintf(obdState,sizeof(obdState),"REQUESTING");
}

bool obdResponseMatchesRequest() {
  if(obdRespLength<2)return false;
  if(obdResp[0]==0x7F)return obdResp[1]==obdService;
  if(obdResp[0]!=(uint8_t)(obdService+0x40))return false;
  return obdService!=1 || (obdRespLength>=2 && obdResp[1]==obdPid);
}

void obdAcceptFrame(const CanFrameRecord &f) {
  if (!obdEnabled || f.extended || f.remote || f.identifier<0x7E8 || f.identifier>0x7EF || f.dataLengthCode<2) return;
  uint8_t type=f.data[0]>>4;
  if (type==0) {
    uint8_t n=f.data[0]&0x0F; if (n>f.dataLengthCode-1) return;
    obdResponseId=f.identifier; obdRespLength=n; memcpy(obdResp,f.data+1,n);
    obdFrameComplete=obdResponseMatchesRequest();
  } else if (type==1 && f.dataLengthCode==8) {
    obdResponseId=f.identifier; obdRespExpected=((f.data[0]&0x0F)<<8)|f.data[1];
    obdRespLength=6; memcpy(obdResp,f.data+2,6); obdRespNextSeq=1; obdFlowControlNeeded=true;
  } else if (type==2 && obdRespExpected && (f.data[0]&0x0F)==obdRespNextSeq) {
    uint8_t n=(uint8_t)min((uint16_t)7,(uint16_t)(obdRespExpected-obdRespLength));
    if (obdRespLength+n<=sizeof(obdResp)) { memcpy(obdResp+obdRespLength,f.data+1,n); obdRespLength+=n; obdRespNextSeq=(obdRespNextSeq+1)&0x0F; }
    if (obdRespLength>=obdRespExpected) { obdRespLength=obdRespExpected; obdFrameComplete=obdResponseMatchesRequest(); obdRespExpected=0; }
  }
}

void obdDecodeResponse() {
  if (obdRespLength<2 || obdResp[0]!=(uint8_t)(obdService+0x40)) return;
  if (obdService==1 && obdRespLength>=3) {
    uint8_t pid=obdResp[1];
    if (obdRespLength>=6 && (pid==0 || pid==0x20 || pid==0x40 || pid==0x60 || pid==0x80 || pid==0xA0 || pid==0xC0)) {
      for(uint8_t bit=0;bit<32;bit++) if(obdResp[2+bit/8]&(0x80>>(bit%8))) {
        uint16_t p=(uint16_t)pid+bit+1; if(p<256) obdSupported[p]=true;
      }
    }
    for(uint8_t i=0;i<sizeof(OBD_POLL_PIDS);i++) if(OBD_POLL_PIDS[i]==pid) {
      for(uint8_t j=0;j<OBD_PID_VALUE_COUNT;j++) if(obdPidValues[j].pid==pid || !obdPidValues[j].pid) {
        obdPidValues[j].pid=pid; obdPidValues[j].length=min((uint8_t)4,(uint8_t)(obdRespLength-2));
        memcpy(obdPidValues[j].bytes,obdResp+2,obdPidValues[j].length); obdPidValues[j].valid=true; break;
      }
    }
  } else if ((obdService==3 || obdService==7 || obdService==0x0A) && obdRespLength>=2) {
    char out[1024]="["; size_t used=1; bool first=true;
    for(uint8_t i=1;i+1<obdRespLength;i+=2) {
      uint16_t code=(obdResp[i]<<8)|obdResp[i+1]; if(!code) continue;
      const char family="PCBU"[(code>>14)&3]; char dtc[6];
      snprintf(dtc,sizeof(dtc),"%c%01X%01X%01X%01X",family,(code>>12)&3,(code>>8)&15,(code>>4)&15,code&15);
      int n=snprintf(out+used,sizeof(out)-used,"%s\"%s\"",first?"":",",dtc); if(n>0) used+=n; first=false;
    }
    snprintf(out+used,sizeof(out)-used,"]"); snprintf(obdDtcJson,sizeof(obdDtcJson),"%s",out);
    if(obdService==3)snprintf(obdDtcCurrent,sizeof(obdDtcCurrent),"%s",out);
    if(obdService==7)snprintf(obdDtcPending,sizeof(obdDtcPending),"%s",out);
    if(obdService==0x0A)snprintf(obdDtcPermanent,sizeof(obdDtcPermanent),"%s",out);
  }
}

int8_t obdNextSupportedPollIndex(uint8_t start) {
  const uint8_t count=sizeof(OBD_POLL_PIDS);
  for(uint8_t index=start;index<count;index++) {
    if(obdSupported[OBD_POLL_PIDS[index]]) return (int8_t)index;
  }
  return -1;
}

void serviceOBD() {
  if (obdStartRequested) {
    obdStartRequested=false;
    if (!canInitialized || !canRxTaskStarted || canTxActive || canTxModeConfigured || canLoggingActive || canLoggingStopping || canLogRotating) { snprintf(obdLastError,sizeof(obdLastError),"Stop CAN capture and other CAN transmission before starting OBD mode"); snprintf(obdState,sizeof(obdState),"ERROR"); return; }
    if(obdRxQueue)xQueueReset(obdRxQueue);
    obdEnabled=true; obdAutoLogging=false; obdBitrate=500000; obdPollIndex=0; obdDtcMode=0; obdInitialRead=false; memset(obdSupported,0,sizeof(obdSupported));memset(obdPidValues,0,sizeof(obdPidValues)); strcpy(obdDtcJson,"[]");strcpy(obdDtcCurrent,"[]");strcpy(obdDtcPending,"[]");strcpy(obdDtcPermanent,"[]");
    if (!reconfigureTWAI(TWAI_MODE_LISTEN_ONLY,obdBitrate)) { obdEnabled=false; snprintf(obdState,sizeof(obdState),"ERROR"); strcpy(obdLastError,"Could not configure 500 kbit/s"); return; }
    snprintf(obdState,sizeof(obdState),"AUTODETECT 500K"); obdSendRequest(1,0); return;
  }
  CanFrameRecord frame; while(obdRxQueue && xQueueReceive(obdRxQueue,&frame,0)==pdTRUE) obdAcceptFrame(frame);
  if (!obdEnabled) return;
  if (obdStopRequested) {
    if (canTxActive || canTxPending || canTxModeConfigured) { canTxActive=false; canTxStopRequested=true; return; }
    obdEnabled=false; obdStopRequested=false;
    if (obdAutoLogging) {
      obdAutoLogging = false;
      stopCANLogging(false);
    }
    uint32_t restoreBitrate=(canLoggingActive||canLoggingStopping)?obdBitrate:CAN_BITRATE;
    reconfigureTWAI(TWAI_MODE_LISTEN_ONLY,restoreBitrate);
    snprintf(obdState,sizeof(obdState),"OFF"); return;
  }
  if (obdFlowControlNeeded && !canTxActive && !canTxPending && !canTxModeConfigured) {
    uint8_t fc[8]={0x30,0,0,0,0,0,0,0}; obdFlowControlNeeded=false;
    obdTransmit(obdResponseId-8,fc,8); return;
  }
  if (obdRequestPending && !canTxActive && !canTxPending && !canTxModeConfigured && !canTxStopRequested) {
    obdRequestPending=false; snprintf(obdState,sizeof(obdState),"WAITING RESPONSE"); obdDeadlineMs=millis()+1200;
  }
  if (obdFrameComplete) { obdFrameComplete=false; obdDecodeResponse();
    if (obdState[0]=='A') { // bitrate probe received
      snprintf(obdState,sizeof(obdState),"CONNECTED %luK",(unsigned long)(obdBitrate/1000));
      if (obdPolling && !canLoggingActive && !canLoggingStopping && !canLogRotating && !canLogFileOpen) {
        if (startCANLogging()) {
          obdAutoLogging = true;
        } else {
          addEvent("WARN", "OBD live PID polling could not auto-start CAN binary logging");
        }
      }
      obdScanGroup=0; obdSendRequest(1,0);
    } else if (obdService==1 && (obdPid%0x20)==0 && obdRespLength>=6) {
      uint32_t mask=((uint32_t)obdResp[2]<<24)|((uint32_t)obdResp[3]<<16)|((uint32_t)obdResp[4]<<8)|obdResp[5];
      if(obdRespLength>=6 && (mask&1)) { obdScanGroup++; if(obdScanGroup<7) { obdSendRequest(1,obdScanGroup*0x20); return; } }
      obdDtcMode=3; obdSendRequest(3,0); return;
    } else if(obdService==3) { obdDtcMode=7; obdSendRequest(7,0); return; }
    else if(obdService==7) { obdDtcMode=0x0A; obdSendRequest(0x0A,0); return; }
    else if(obdService==0x0A) { int8_t n=obdNextSupportedPollIndex(0);if(n>=0){obdInitialRead=true;obdPollIndex=n;obdSendRequest(1,OBD_POLL_PIDS[obdPollIndex]);return;}snprintf(obdState,sizeof(obdState),"READY"); }
    else if(obdService==1 && obdInitialRead) { int8_t n=obdNextSupportedPollIndex(obdPollIndex+1); if(n>=0){obdPollIndex=n;obdSendRequest(1,OBD_POLL_PIDS[obdPollIndex]);return;} obdInitialRead=false;snprintf(obdState,sizeof(obdState),"READY");obdNextPollMs=millis()+obdPollIntervalMs; }
    else if(obdService==1) { snprintf(obdState,sizeof(obdState),"READY"); obdNextPollMs=millis()+obdPollIntervalMs; }
  }
  if (strcmp(obdState,"WAITING RESPONSE")==0 && (int32_t)(millis()-obdDeadlineMs)>=0) {
    if (obdService==1 && obdPid==0 && obdBitrate==500000 && !obdScanGroup) {
      obdBitrate=250000; if(reconfigureTWAI(TWAI_MODE_LISTEN_ONLY,obdBitrate)) { snprintf(obdState,sizeof(obdState),"AUTODETECT 250K"); obdSendRequest(1,0); return; }
    }
    if(obdService==1 && obdPid!=0) {
      if(obdInitialRead){int8_t n=obdNextSupportedPollIndex(obdPollIndex+1);if(n>=0){obdPollIndex=n;obdSendRequest(1,OBD_POLL_PIDS[obdPollIndex]);return;}obdInitialRead=false;}
      snprintf(obdState,sizeof(obdState),"READY");obdNextPollMs=millis()+obdPollIntervalMs;return;
    }
    if(obdService==3){obdSendRequest(7,0);return;} if(obdService==7){obdSendRequest(0x0A,0);return;}
    if(obdService==0x0A){obdInitialRead=true;obdPollIndex=0;obdSendRequest(1,OBD_POLL_PIDS[0]);return;}
    snprintf(obdLastError,sizeof(obdLastError),"No ECU response at %lu kbit/s",(unsigned long)(obdBitrate/1000)); snprintf(obdState,sizeof(obdState),"NO RESPONSE");
    obdStopRequested=true; return;
  }
  if (obdPolling && strcmp(obdState,"READY")==0 && (int32_t)(millis()-obdNextPollMs)>=0) {
    int8_t n=obdNextSupportedPollIndex(obdPollIndex+1);if(n<0)n=obdNextSupportedPollIndex(0);
    if(n>=0){obdPollIndex=(uint8_t)n;obdSendRequest(1,OBD_POLL_PIDS[obdPollIndex]);}else obdNextPollMs=millis()+obdPollIntervalMs;
  }
}

String makeOBDJson() {
  String j="{\"state\":\""+String(obdState)+"\",\"enabled\":"+String(obdEnabled?"true":"false")+",\"polling\":"+String(obdPolling?"true":"false")+",\"bitrate\":"+String(obdBitrate)+",\"lastError\":\""+jsonEscape(String(obdLastError))+"\",\"supported\":[";bool sf=true;for(uint16_t p=1;p<256;p++)if(obdSupported[p]){if(!sf)j+=",";sf=false;j+=String(p);}j+="],\"dtcs\":{\"current\":"+String(obdDtcCurrent)+",\"pending\":"+String(obdDtcPending)+",\"permanent\":"+String(obdDtcPermanent)+"},\"pids\":["; bool first=true;
  for(uint8_t i=0;i<OBD_PID_VALUE_COUNT;i++) if(obdPidValues[i].valid) { if(!first)j+=",";first=false;j+="{\"pid\":"+String(obdPidValues[i].pid)+",\"name\":\""; for(uint8_t n=0;n<sizeof(OBD_POLL_PIDS);n++)if(OBD_POLL_PIDS[n]==obdPidValues[i].pid)j+=obdPidNames[n]; j+="\",\"bytes\":[";for(uint8_t b=0;b<obdPidValues[i].length;b++){if(b)j+=",";j+=String(obdPidValues[i].bytes[b]);}j+="]}"; }
  j+="]}"; return j;
}
void handleOBDStatus(){uint32_t s=micros();sendHttpResponse(200,"application/json",makeOBDJson());recordHttp("GET","/api/obd",s,200);}
void handleOBDStart(){uint32_t s=micros();obdPolling=server.arg("poll")=="1";uint32_t v=server.arg("interval").toInt();if(v>=500&&v<=60000)obdPollIntervalMs=v;obdStopRequested=false;obdStartRequested=true;sendHttpResponse(202,"application/json","{\"accepted\":true}");recordHttp("POST","/api/obd/start",s,202);}
void handleOBDStop(){uint32_t s=micros();obdPolling=false;obdStopRequested=true;sendHttpResponse(202,"application/json","{\"accepted\":true}");recordHttp("POST","/api/obd/stop",s,202);}
void handleOBDCodes(){uint32_t s=micros();bool accepted=true;if(!obdEnabled){obdStartRequested=true;obdPolling=false;}else if(strcmp(obdState,"READY")==0){obdDtcMode=3;obdSendRequest(3,0);}else accepted=false;sendHttpResponse(accepted?202:409,"application/json",accepted?"{\"accepted\":true}":"{\"error\":\"OBD transaction is busy\"}");recordHttp("POST","/api/obd/codes",s,accepted?202:409);}

// CAN binary logger. Only the Arduino loop task accesses the SD file. The
// high-priority CAN task copies records into a bounded FreeRTOS queue and never
// waits for SD I/O. A full queue causes an explicitly counted logging drop.
// -----------------------------------------------------------------------------

uint32_t getCANLogMaxRecords() {
  if (canLogMaxFileSizeBytes <= sizeof(CanLogFileHeader)) return 0;
  return (canLogMaxFileSizeBytes - sizeof(CanLogFileHeader)) / sizeof(CanLogRecord);
}

bool openNextCANLogFile() {
  char path[40];
  bool found = false;
  for (uint32_t i = canLogFileSequence + 1; i <= 99999; ++i) {
    snprintf(path, sizeof(path), "/diag/CAN_%05lu.BIN", (unsigned long)i);
    if (!SD.exists(path)) { canLogFileSequence = i; found = true; break; }
  }
  if (!found) {
    canLogWriteFailures++;
    addEvent("ERROR", "CAN capture stopped: no unused capture filename available");
    return false;
  }

  canLogFile = SD.open(path, FILE_WRITE);
  if (!canLogFile) {
    canLogWriteFailures++;
    addEvent("ERROR", "CAN capture stopped: could not create next rotated file");
    return false;
  }

  CanLogFileHeader header = {};
  memcpy(header.magic, "SCNL", 4);
  header.formatVersion = CAN_LOG_FORMAT_VERSION;
  header.headerSize = sizeof(CanLogFileHeader);
  header.recordSize = sizeof(CanLogRecord);
  header.bitrate = canCurrentBitrate;
  header.bootId = faultBootId;
  header.startTimestampUs = (uint64_t)esp_timer_get_time();
  size_t written = canLogFile.write((const uint8_t *)&header, sizeof(header));
  canLogFile.flush();
  if (written != sizeof(header)) {
    canLogFile.close();
    canLogWriteFailures++;
    addEvent("ERROR", "CAN capture stopped: next file header write failed");
    return false;
  }

  snprintf(canLogCurrentPath, sizeof(canLogCurrentPath), "%s", path);
  canLogFileOpen = true;
  canLogCurrentFileRecords = 0;
  canLogFilesCreated++;
  return true;
}

bool setCANLogFileSizeMiB(uint32_t mib, bool persist) {
  if (mib < CAN_LOG_MIN_FILE_SIZE_MIB || mib > CAN_LOG_MAX_FILE_SIZE_MIB) return false;
  if (canLoggingActive || canLoggingStopping || canLogRotating || canLogFileOpen) return false;
  uint32_t bytes = mib * 1024UL * 1024UL;
  if (persist) {
    if (!diagnosticPreferences.begin("diagcfg", false)) return false;
    size_t saved = diagnosticPreferences.putUInt("canFileMiB", mib);
    diagnosticPreferences.end();
    if (saved == 0) return false;
  }
  canLogMaxFileSizeBytes = bytes;
  return true;
}

bool startCANLogging() {
  if (!sdReady) { Serial.println(F("[CAN LOG] SD card is not mounted.")); return false; }
  if (canLoggingActive || canLogFileOpen) { Serial.println(F("[CAN LOG] Capture already active.")); return false; }
  if (!canLogQueue) { Serial.println(F("[CAN LOG] Logging queue unavailable.")); return false; }
  if (sdOperationActive) { Serial.println(F("[CAN LOG] SD is busy; try again.")); return false; }

  xQueueReset(canLogQueue);
  canLogFileSequence = 0;
  canLogCurrentFileRecords = 0;
  canLogRotationCount = 0;
  sdOperationActive = true;
  if (!openNextCANLogFile()) {
    sdOperationActive = false;
    return false;
  }
  canLoggingStopping = false;
  canLogRotating = false;
  canLogFramesQueued = 0;
  canLogFramesWritten = 0;
  canLogQueueDrops = 0;
  diagnosticCaptureLastDropCount = 0;
  canLogWriteFailures = 0;
  canLogWriteOperations = 0;
  canLogLastWriteMs = 0;
  canLogMaxWriteMs = 0;
  canLogLastBatchRecords = 0;
  canLogQueueHighWater = 0;
  canLogStartTimestampUs = (uint32_t)esp_timer_get_time();
  canLogLastFlushMs = millis();
  portENTER_CRITICAL(&canMux);
  canLoggingActive = true;
  portEXIT_CRITICAL(&canMux);
  sdOperationActive = false;
  refreshSDUsageInformation();
  addEvent("INFO", "CAN binary capture started");
  Serial.print(F("[CAN LOG] Capture started: ")); Serial.println(canLogCurrentPath);
  return true;
}

void serviceCANLogger() {
  if (!canLogFileOpen || !canLogQueue || sdOperationActive) return;

  // Rotate at a file boundary. Pause only the logger enqueue path while the
  // current file is closed and the next header is created; queued records are
  // deliberately retained and written to the new file after rotation. The
  // receive task remains enabled, so no intentional capture gap is introduced.
  if (canLogRotating) {
    bool resumeAfterRotation = !canLoggingStopping;
    uint32_t waitStarted = millis();
    for (;;) {
      uint32_t inFlight;
      portENTER_CRITICAL(&canMux);
      inFlight = canLogEnqueueInFlight;
      portEXIT_CRITICAL(&canMux);
      if (inFlight == 0) break;
      if ((uint32_t)(millis() - waitStarted) >= 50) return;
      vTaskDelay(1);
    }

    sdOperationActive = true;
    canLogFile.flush();
    canLogFile.close();
    canLogFileOpen = false;
    bool opened = openNextCANLogFile();
    sdOperationActive = false;
    if (!opened) {
      canLogQueueDrops += uxQueueMessagesWaiting(canLogQueue);
      xQueueReset(canLogQueue);
      canLogRotating = false;
      canLoggingStopping = false;
      canLoggingActive = false;
      addEvent("ERROR", "CAN capture stopped because file rotation failed");
      return;
    }
    canLogRotationCount++;
    canLogRotating = false;
    if (resumeAfterRotation) {
      addEvent("INFO", "CAN capture file rotated; logging continued");
    } else {
      canLoggingStopping = true;
      addEvent("INFO", "CAN capture rotation completed for requested stop");
    }
    refreshSDUsageInformation();
    return;
  }

  uint32_t maxRecordsPerFile = getCANLogMaxRecords();
  if (canLogCurrentFileRecords >= maxRecordsPerFile) {
    canLogRotating = true;
    return;
  }
  uint32_t recordsRemaining = maxRecordsPerFile - canLogCurrentFileRecords;
  uint8_t batchLimit = recordsRemaining < CAN_LOG_BATCH_RECORDS
                           ? (uint8_t)recordsRemaining
                           : CAN_LOG_BATCH_RECORDS;
  CanLogRecord batch[CAN_LOG_BATCH_RECORDS];
  uint8_t count = 0;
  while (count < batchLimit &&
         xQueueReceive(canLogQueue, &batch[count], 0) == pdTRUE) {
    count++;
  }
  if (count == 0) {
    if (canLoggingStopping && uxQueueMessagesWaiting(canLogQueue) == 0) {
      stopCANLogging(true);
    }
    return;
  }

  sdOperationActive = true;
  uint32_t started = millis();
  size_t bytesExpected = (size_t)count * sizeof(CanLogRecord);
  size_t bytesWritten = canLogFile.write((const uint8_t *)batch, bytesExpected);
  canLogFile.flush();
  canLogLastWriteMs = millis() - started;
  if (canLogLastWriteMs > canLogMaxWriteMs) canLogMaxWriteMs = canLogLastWriteMs;
  canLogWriteOperations++;
  canLogLastBatchRecords = count;
  recordDiagnostic(DIAG_ID_CAN_LOG_WRITE_MS, DIAG_TYPE_U32, canLogLastWriteMs, count);
  recordDiagnostic(DIAG_ID_CAN_LOG_BATCH_RECORDS, DIAG_TYPE_U32, count,
                   canLogQueue ? uxQueueMessagesWaiting(canLogQueue) : 0);
  if (bytesWritten == bytesExpected) {
    canLogFramesWritten += count;
    canLogCurrentFileRecords += count;
    if (canLogCurrentFileRecords >= maxRecordsPerFile) {
      canLogRotating = true;
      addEvent("INFO", "CAN capture file size threshold reached; rotating");
      recordAlwaysDiagnosticEvent(1, 0xC101,
                                  "CAN capture file rotated at configured size",
                                  canLogCurrentFileRecords, canLogMaxFileSizeBytes);
    }
  } else {
    canLogWriteFailures++;
    canLogQueueDrops += count;
    addEvent("ERROR", "CAN capture write failed; capture stopped to prevent silent corruption");
    portENTER_CRITICAL(&canMux);
    canLoggingActive = false;
    portEXIT_CRITICAL(&canMux);
    uint32_t waitStarted = millis();
    for (;;) {
      uint32_t inFlight;
      portENTER_CRITICAL(&canMux); inFlight = canLogEnqueueInFlight; portEXIT_CRITICAL(&canMux);
      if (inFlight == 0 || millis() - waitStarted >= 50) break;
      vTaskDelay(1);
    }
    canLogQueueDrops += uxQueueMessagesWaiting(canLogQueue);
    xQueueReset(canLogQueue);
    canLoggingStopping = true;
  }
  sdOperationActive = false;

  if (canLogRotating) return;
  if (canLoggingStopping && uxQueueMessagesWaiting(canLogQueue) == 0) {
    stopCANLogging(true);
  }
}

bool stopCANLogging(bool reportResult) {
  if (!canLogFileOpen) {
    if (reportResult) Serial.println(F("[CAN LOG] No capture file is open."));
    return false;
  }
  portENTER_CRITICAL(&canMux);
  canLoggingActive = false;
  portEXIT_CRITICAL(&canMux);
  // Wait for any receive-task iteration that observed the previous active
  // state to finish its non-blocking queue send. No new enqueue can begin once
  // canLoggingActive has been cleared under the same critical section.
  uint32_t waitStarted = millis();
  for (;;) {
    uint32_t inFlight;
    portENTER_CRITICAL(&canMux);
    inFlight = canLogEnqueueInFlight;
    portEXIT_CRITICAL(&canMux);
    if (inFlight == 0 || millis() - waitStarted >= 50) break;
    vTaskDelay(1);
  }
  if (canLogQueue && uxQueueMessagesWaiting(canLogQueue) > 0) {
    canLoggingStopping = true;
    if (reportResult) Serial.println(F("[CAN LOG] Stop requested; draining queued records."));
    return true;
  }
  if (sdOperationActive) { canLoggingStopping = true; return true; }
  sdOperationActive = true;
  canLogFile.flush();
  canLogFile.close();
  canLogFileOpen = false;
  canLoggingStopping = false;
  canLogRotating = false;
  sdOperationActive = false;
  refreshSDUsageInformation();
  addEvent("INFO", "CAN binary capture stopped and file closed");
  if (reportResult) {
    Serial.print(F("[CAN LOG] Capture finalized: ")); Serial.println(canLogCurrentPath);
    printCANLoggingStatus();
  }
  return true;
}

void printCANLoggingStatus() {
  Serial.println(); Serial.println(F("CAN BINARY LOGGING")); Serial.println(F("------------------"));
  Serial.print(F("State:                ")); Serial.println(canLogRotating ? F("ROTATING FILE") : (canLoggingActive ? F("RECORDING") : (canLoggingStopping ? F("STOPPING / DRAINING") : F("STOPPED"))));
  Serial.print(F("File:                 ")); Serial.println(canLogCurrentPath[0] ? canLogCurrentPath : "None");
  Serial.print(F("Format version:       ")); Serial.println(CAN_LOG_FORMAT_VERSION);
  Serial.print(F("Record size:          ")); Serial.print(sizeof(CanLogRecord)); Serial.println(F(" bytes"));
  Serial.print(F("File size limit:      ")); Serial.print(canLogMaxFileSizeBytes / (1024UL * 1024UL)); Serial.println(F(" MiB"));
  Serial.print(F("Records per file:     ")); Serial.println(getCANLogMaxRecords());
  Serial.print(F("Current file records: ")); Serial.println(canLogCurrentFileRecords);
  Serial.print(F("Current file size:    "));
  Serial.print(sizeof(CanLogFileHeader) + (uint64_t)canLogCurrentFileRecords * sizeof(CanLogRecord));
  Serial.println(F(" bytes"));
  Serial.print(F("Files created:        ")); Serial.println(canLogFilesCreated);
  Serial.print(F("Rotations this run:   ")); Serial.println(canLogRotationCount);
  Serial.print(F("Frames queued:        ")); Serial.println(canLogFramesQueued);
  Serial.print(F("Frames written:       ")); Serial.println(canLogFramesWritten);
  Serial.print(F("Queue depth:          ")); Serial.println(canLogQueue ? uxQueueMessagesWaiting(canLogQueue) : 0);
  Serial.print(F("Queue high-water:     ")); Serial.println(canLogQueueHighWater);
  Serial.print(F("Queue/write drops:    ")); Serial.println(canLogQueueDrops);
  Serial.print(F("Write failures:       ")); Serial.println(canLogWriteFailures);
  Serial.print(F("Write operations:     ")); Serial.println(canLogWriteOperations);
  Serial.print(F("Last/max write:       ")); Serial.print(canLogLastWriteMs); Serial.print(F(" / ")); Serial.print(canLogMaxWriteMs); Serial.println(F(" ms"));
  Serial.print(F("Last batch:           ")); Serial.println(canLogLastBatchRecords);
}

String makeCANLoggingJson() {
  String json = "{";
  json += "\"active\":" + String(canLoggingActive ? "true" : "false") + ",";
  json += "\"stopping\":" + String(canLoggingStopping ? "true" : "false") + ",";
  json += "\"rotating\":" + String(canLogRotating ? "true" : "false") + ",";
  json += "\"fileOpen\":" + String(canLogFileOpen ? "true" : "false") + ",";
  json += "\"file\":\"" + jsonEscape(String(canLogCurrentPath)) + "\",";
  json += "\"formatVersion\":" + String(CAN_LOG_FORMAT_VERSION) + ",";
  json += "\"recordSize\":" + String(sizeof(CanLogRecord)) + ",";
  json += "\"maxFileSizeBytes\":" + String(canLogMaxFileSizeBytes) + ",";
  json += "\"maxRecords\":" + String(getCANLogMaxRecords()) + ",";
  json += "\"currentFileRecords\":" + String(canLogCurrentFileRecords) + ",";
  json += "\"currentFileSizeBytes\":" + String((uint32_t)(sizeof(CanLogFileHeader) + (uint64_t)canLogCurrentFileRecords * sizeof(CanLogRecord))) + ",";
  json += "\"rotationCount\":" + String(canLogRotationCount) + ",";
  json += "\"fileSizeMiB\":" + String(canLogMaxFileSizeBytes / (1024UL * 1024UL)) + ",";
  json += "\"framesQueued\":" + String(canLogFramesQueued) + ",";
  json += "\"framesWritten\":" + String(canLogFramesWritten) + ",";
  json += "\"queueDepth\":" + String(canLogQueue ? uxQueueMessagesWaiting(canLogQueue) : 0) + ",";
  json += "\"queueHighWater\":" + String(canLogQueueHighWater) + ",";
  json += "\"queueDrops\":" + String(canLogQueueDrops) + ",";
  json += "\"writeFailures\":" + String(canLogWriteFailures) + ",";
  json += "\"writeOperations\":" + String(canLogWriteOperations) + ",";
  json += "\"lastWriteMs\":" + String(canLogLastWriteMs) + ",";
  json += "\"maxWriteMs\":" + String(canLogMaxWriteMs) + ",";
  json += "\"lastBatchRecords\":" + String(canLogLastBatchRecords) + "}";
  return json;
}

String makeCANFramesJson() {
  CanFrameRecord snapshot[CAN_FRAME_HISTORY_SIZE];
  uint8_t count = 0;

  portENTER_CRITICAL(&canMux);
  count = canFrameHistoryCount;
  uint8_t first = (canFrameHistoryHead + CAN_FRAME_HISTORY_SIZE - count) % CAN_FRAME_HISTORY_SIZE;
  for (uint8_t i = 0; i < count; i++) {
    snapshot[i] = canFrameHistory[(first + i) % CAN_FRAME_HISTORY_SIZE];
  }
  portEXIT_CRITICAL(&canMux);

  String json;
  json.reserve(3000);
  json = "{\"frames\":[";
  for (uint8_t i = 0; i < count; i++) {
    const CanFrameRecord &frame = snapshot[i];
    if (i) json += ",";
    json += "{\"timestampUs\":" + String((unsigned long long)frame.timestampUs);
    json += ",\"id\":" + String(frame.identifier);
    json += ",\"extended\":" + String(frame.extended ? "true" : "false");
    json += ",\"remote\":" + String(frame.remote ? "true" : "false");
    json += ",\"direction\":\"" + String(frame.selfReceived ? "SELF" : (frame.transmitted ? "TX" : "RX")) + "\"";
    json += ",\"dlc\":" + String(frame.dataLengthCode);
    json += ",\"data\":[";
    for (uint8_t b = 0; b < frame.dataLengthCode && !frame.remote; b++) {
      if (b) json += ",";
      json += String(frame.data[b]);
    }
    json += "]}";
  }
  json += "]}";
  return json;
}

void printCANFrames(uint8_t requestedCount) {
  CanFrameRecord snapshot[CAN_FRAME_HISTORY_SIZE];
  uint8_t count = 0;
  uint8_t limit = constrain(requestedCount, 1, CAN_FRAME_HISTORY_SIZE);

  portENTER_CRITICAL(&canMux);
  uint8_t available = canFrameHistoryCount;
  count = available < limit ? available : limit;
  uint8_t firstAvailable = (canFrameHistoryHead + CAN_FRAME_HISTORY_SIZE - available) % CAN_FRAME_HISTORY_SIZE;
  uint8_t first = (firstAvailable + available - count) % CAN_FRAME_HISTORY_SIZE;
  for (uint8_t i = 0; i < count; i++) {
    snapshot[i] = canFrameHistory[(first + i) % CAN_FRAME_HISTORY_SIZE];
  }
  portEXIT_CRITICAL(&canMux);

  Serial.println();
  Serial.println(F("RECENT CAN FRAMES (timestamps are microseconds since boot)"));
  Serial.println(F("---------------------------------------------------------"));
  if (!count) {
    Serial.println(F("No CAN frames received."));
    return;
  }
  for (uint8_t i = 0; i < count; i++) {
    const CanFrameRecord &frame = snapshot[i];
    Serial.printf("%llu us  %s  ID=0x%0*lX  %s  %s  DLC=%u  DATA=",
                  (unsigned long long)frame.timestampUs,
                  frame.selfReceived ? "SELF" : (frame.transmitted ? "TX" : "RX"),
                  frame.extended ? 8 : 3,
                  (unsigned long)frame.identifier,
                  frame.extended ? "EXT" : "STD",
                  frame.remote ? "RTR" : "DATA",
                  frame.dataLengthCode);
    if (frame.remote) {
      Serial.print(F("<remote request>"));
    } else {
      for (uint8_t b = 0; b < frame.dataLengthCode; b++) {
        if (b) Serial.print(' ');
        if (frame.data[b] < 16) Serial.print('0');
        Serial.print(frame.data[b], HEX);
      }
    }
    Serial.println();
  }
  Serial.println();
}

void updateCANState() {
  if (!canDriverInstalled || canReconfiguring) return;
  if (millis() - canLastStatePollMs < 100) return;
  canLastStatePollMs = millis();

  twai_status_info_t info;
  esp_err_t result = twai_get_status_info(&info);
  if (result != ESP_OK) {
    canInitialized = false;
    canLastError = (uint32_t)result;
    canStateText = "STATUS ERROR";
    if (!isFaultActive(FAULT_CAN_DRIVER)) {
      setFault(FAULT_CAN_DRIVER, "CAN", 3, "TWAI status query failed");
    }
    return;
  }

  portENTER_CRITICAL(&canMux);
  canDriverRxQueueDepth = info.msgs_to_rx;
  if (canDriverRxQueueDepth > canDriverRxQueueMaxDepth) {
    canDriverRxQueueMaxDepth = canDriverRxQueueDepth;
  }
  canDriverRxMissedCount = info.rx_missed_count;
  canDriverRxOverrunCount = info.rx_overrun_count;
  canDriverRxErrorCounter = info.rx_error_counter;
  canDriverTxErrorCounter = info.tx_error_counter;
  canDriverBusErrorCount = info.bus_error_count;
  canDriverArbitrationLostCount = info.arb_lost_count;
  canDriverTxFailedCount = info.tx_failed_count;
  portEXIT_CRITICAL(&canMux);



  switch (info.state) {
    case TWAI_STATE_RUNNING:
      canInitialized = true;
      if (canRxTaskStarted) {
        canStateText = canTxModeConfigured ? (canTxConfiguredNoAck ? "RUNNING - TX NO-ACK" : "RUNNING - TX NORMAL") : "RUNNING - LISTEN ONLY";
        if (isFaultActive(FAULT_CAN_DRIVER)) {
          clearFault(FAULT_CAN_DRIVER, "TWAI controller returned to running state");
        }
      } else {
        canStateText = "RX TASK FAILED";
        if (!isFaultActive(FAULT_CAN_DRIVER)) {
          setFault(FAULT_CAN_DRIVER, "CAN", 8, "CAN receive task is not running");
        }
      }
      if (canRecoveryRequested) canRecoveryCount++;
      canRecoveryRequested = false;
      canBusOffLatched = false;
      break;
    case TWAI_STATE_BUS_OFF:
      canInitialized = false;
      canStateText = "BUS OFF";
      if (canTxActive || canTxPending || canTxModeConfigured) {
        canTxActive = false;
        canTxPending = false;
        clearCANTxEchoExpectation();
        canTxStopRequested = true;
        canTxFailureLatched = true;
        canTxLastError = (uint32_t)ESP_FAIL;
        snprintf(canTxState, sizeof(canTxState), "BUS OFF - TX STOPPED");
        addEvent("ERROR", "CAN bus-off stopped TX; transmission will not resume automatically after recovery");
      }
      if (!canBusOffLatched) {
        canBusOffCount++;
        canBusOffLatched = true;
      }
      if (!canRecoveryRequested) {
        esp_err_t recovery = twai_initiate_recovery();
        canLastError = (uint32_t)recovery;
        canRecoveryRequested = (recovery == ESP_OK);
        if (canRecoveryRequested) {
          canRecoveryAttempts++;
          canStateText = "RECOVERING";
          enqueueFaultEvent("CAN", "RECOVERY_ATTEMPT", 4, "TWAI bus-off recovery requested");
        } else {
          setFault(FAULT_CAN_DRIVER, "CAN", 4, "TWAI bus-off recovery request failed");
        }
      }
      if (!isFaultActive(FAULT_CAN_DRIVER)) {
        setFault(FAULT_CAN_DRIVER, "CAN", 4, "TWAI controller entered bus-off state");
      }
      break;
    case TWAI_STATE_RECOVERING:
      canInitialized = false;
      canStateText = "RECOVERING";
      break;
    case TWAI_STATE_STOPPED:
      canInitialized = false;
      canStateText = canRecoveryRequested ? "RECOVERY RESTARTING" : "STOPPED";
      if (!canRecoveryRequested && !isFaultActive(FAULT_CAN_DRIVER)) {
        setFault(FAULT_CAN_DRIVER, "CAN", 6, "TWAI controller stopped unexpectedly");
      }
      if (canRecoveryRequested) {
        esp_err_t restartResult = twai_start();
        canLastError = (uint32_t)restartResult;
        if (restartResult != ESP_OK) {
          canStateText = "RESTART FAILED";
          setFault(FAULT_CAN_DRIVER, "CAN", 5, "TWAI restart after bus-off recovery failed");
          canRecoveryRequested = false;
        }
      }
      break;
    default:
      canInitialized = false;
      canStateText = "UNKNOWN STATE";
      setFault(FAULT_CAN_DRIVER, "CAN", 7, "TWAI controller reported an unknown state");
      break;
  }
}

// -----------------------------------------------------------------------------
// Nonblocking WS2812 LED diagnostics
// -----------------------------------------------------------------------------

void setLedColor(uint8_t red, uint8_t green, uint8_t blue) {
  // Arduino-ESP32 3.3.x provides this RMT-backed WS2812 helper. Explicit GRB
  // order matches the standard WS2812B data order; arguments remain RGB.
  // A one-pixel RMT frame is transmitted synchronously; the application
  // pattern scheduler itself remains nonblocking and calls this only on edges.
  rgbLedWriteOrdered(RGB_LED_DATA_PIN, LED_COLOR_ORDER_GRB, red, green, blue);
}

void setLedRed(uint8_t brightness) {
  setLedColor(brightness, 0, 0);
}

void initializeLed() {
  setLedRed(0);
  ledInitialized = true;
  ledPattern = LED_PATTERN_STARTUP;
  ledStartupStep = 0;
  ledNextActionMs = millis();
  ledLastHeartbeatMs = millis();
}

void requestLedTransition() {
  ledTransitionPending = true;
}

const char *getLedPatternText() {
  if (!ledInitialized) return "NOT INITIALIZED";
  switch (ledPattern) {
    case LED_PATTERN_STARTUP: return "STARTUP";
    case LED_PATTERN_HEARTBEAT: return "HEARTBEAT";
    case LED_PATTERN_TRANSITION: return "TRANSITION";
    case LED_PATTERN_FAULT: return "FAULT";
    default: return getActiveFaultCount() ? "FAULT WAIT" : "HEALTHY IDLE";
  }
}

int findNextFaultSubsystem(int startIndex) {
  for (int offset = 0; offset < 3; offset++) {
    int index = (startIndex + offset) % 3;
    const char *name = index == 0 ? "WIFI" : (index == 1 ? "SD" : "CAN");
    if (isSubsystemFaultActive(name)) return index;
  }
  return -1;
}

void startLedTransitionPattern() {
  ledPattern = LED_PATTERN_TRANSITION;
  setLedRed(12);
  ledNextActionMs = millis() + 180;
}

void startLedFaultPattern(uint8_t subsystemIndex) {
  ledPattern = LED_PATTERN_FAULT;
  ledFaultSubsystem = subsystemIndex;
  ledFaultFlashesRemaining = subsystemIndex + 1;
  ledFaultGap = false;
  setLedRed(32);
  ledNextActionMs = millis() + 85;
}

void updateLed() {
  if (!ledInitialized) return;
  if (diagnosticLedActive || diagnosticLedAwaitingConfirmation) return;  // Preserve the diagnostic LED result until operator confirmation.
  uint32_t now = millis();
  if ((int32_t)(now - ledNextActionMs) < 0) return;

  // Startup is a distinct 1-long + 2-short red sequence.
  if (ledPattern == LED_PATTERN_STARTUP) {
    static const uint16_t durations[] = {130, 100, 65, 90, 65, 100};
    if ((ledStartupStep % 2) == 0) setLedRed(20);
    else setLedRed(0);
    ledNextActionMs = now + durations[ledStartupStep];
    ledStartupStep++;
    if (ledStartupStep >= 6) {
      setLedRed(0);
      ledPattern = LED_PATTERN_IDLE;
      ledLastHeartbeatMs = now;
      ledNextActionMs = now;
    }
    return;
  }

  if (ledPattern == LED_PATTERN_HEARTBEAT) {
    setLedRed(0);
    ledPattern = LED_PATTERN_IDLE;
    ledLastHeartbeatMs = now;
    ledNextActionMs = now;
    return;
  }

  if (ledPattern == LED_PATTERN_TRANSITION) {
    setLedRed(0);
    ledPattern = LED_PATTERN_IDLE;
    ledTransitionPending = false;
    ledLastHeartbeatMs = now;
    ledNextActionMs = now;
    return;
  }

  if (ledPattern == LED_PATTERN_FAULT) {
    if (ledFaultSubsystem == 0xFF) {
      ledPattern = LED_PATTERN_IDLE;
      ledFaultSubsystem = 0;
      ledNextActionMs = now;
      return;
    }
    if (!ledFaultGap) {
      setLedRed(0);
      ledFaultFlashesRemaining--;
      if (ledFaultFlashesRemaining > 0) {
        ledFaultGap = true;
        ledNextActionMs = now + 125;
      } else {
        ledFaultGap = false;
        ledNextActionMs = now + 700;
        // A completed subsystem code is followed by the next active code.
        int next = findNextFaultSubsystem((ledFaultSubsystem + 1) % 3);
        if (next >= 0 && next != ledFaultSubsystem) {
          ledFaultSubsystem = (uint8_t)next;
          ledFaultFlashesRemaining = ledFaultSubsystem + 1;
          ledFaultGap = true;
        } else {
          ledFaultSubsystem = 0xFF;
        }
      }
    } else {
      if (ledFaultSubsystem == 0xFF) {
        ledPattern = LED_PATTERN_IDLE;
        ledFaultSubsystem = 0;
        ledNextActionMs = now;
      } else {
        setLedRed(32);
        ledFaultGap = false;
        ledNextActionMs = now + 85;
      }
    }
    return;
  }

  // IDLE: faults take priority, then a queued transition indication, then the
  // very short healthy heartbeat every ten seconds.
  int firstFault = findNextFaultSubsystem(0);
  if (firstFault >= 0) {
    startLedFaultPattern((uint8_t)firstFault);
    return;
  }

  if (ledTransitionPending) {
    startLedTransitionPattern();
    return;
  }

  if (now - ledLastHeartbeatMs >= LED_HEARTBEAT_INTERVAL_MS) {
    ledPattern = LED_PATTERN_HEARTBEAT;
    setLedRed(6);
    ledNextActionMs = now + LED_HEARTBEAT_PULSE_MS;
  }
}

// -----------------------------------------------------------------------------
// Wi-Fi AP + infrastructure station
// -----------------------------------------------------------------------------

void startWiFi() {
  Serial.println(F("[Wi-Fi] Starting AP+STA mode..."));

  WiFi.mode(WIFI_AP_STA);
  WiFi.setSleep(false);
  WiFi.setAutoReconnect(true);

  wifiApStarted = WiFi.softAP(WIFI_AP_SSID, WIFI_AP_PASSWORD);

  if (wifiApStarted) {
    clearFault(FAULT_WIFI_AP, "Wi-Fi access point started successfully");
    addEvent("INFO", "Wi-Fi access point started");
    Serial.println(F("[Wi-Fi] AP: PASS"));
    Serial.print(F("[Wi-Fi] AP SSID: "));
    Serial.println(WIFI_AP_SSID);
    Serial.print(F("[Wi-Fi] AP IP:   "));
    Serial.println(WiFi.softAPIP());
  } else {
    setFault(FAULT_WIFI_AP, "WIFI", 1, "Wi-Fi access point failed to start");
    addEvent("ERROR", "Wi-Fi access point failed to start");
    Serial.println(F("[Wi-Fi] AP: FAIL"));
  }

  if (configuredStaSsid.length() > 0) {
    Serial.println(F("[Wi-Fi] Saved infrastructure network found."));
    startStationConnection(configuredStaSsid, configuredStaPassword, false);
  } else {
    Serial.println(F("[Wi-Fi] No saved infrastructure credentials."));
  }
}

void startStationConnection(const String &ssid, const String &password, bool saveCredentials) {
  if (ssid.length() == 0 || ssid.length() > 32 || password.length() > 63 ||
      (password.length() > 0 && password.length() < 8)) {
    Serial.println(F("[Wi-Fi] Invalid credentials. SSID: 1-32 chars; password: empty or 8-63 chars."));
    addEvent("WARN", "Rejected invalid Wi-Fi credentials");
    return;
  }

  configuredStaSsid = ssid;
  configuredStaPassword = password;

  if (saveCredentials && preferencesReady) {
    preferences.putString("ssid", configuredStaSsid);
    preferences.putString("pass", configuredStaPassword);
    addEvent("INFO", "Infrastructure credentials saved");
  }

  wifiStaManuallyDisconnected = false;
  if (isFaultActive(FAULT_WIFI_STA)) {
    enqueueFaultEvent("WIFI", "RECOVERY_ATTEMPT", activeFaults[FAULT_WIFI_STA].code,
                      "Retrying infrastructure Wi-Fi connection");
  }
  wifiStaConnecting = true;
  wifiStaConnected = false;
  wifiStaWasConnected = false;
  staAttemptStartedMs = millis();
  nextStaRetryMs = 0;
  staConnectAttempts++;

  Serial.print(F("[Wi-Fi] Connecting to infrastructure SSID: "));
  Serial.println(configuredStaSsid);
  Serial.println(F("[Wi-Fi] Password not displayed."));
  Serial.print(F("[Wi-Fi] Connection attempt: "));
  Serial.println(staConnectAttempts);

  addEvent("INFO", "Infrastructure connection started");

  WiFi.mode(WIFI_AP_STA);
  WiFi.disconnect(false, false);
  delay(50);
  WiFi.begin(configuredStaSsid.c_str(), configuredStaPassword.c_str());
}

void updateWiFiState() {
  wl_status_t currentStatus = WiFi.status();

  if (currentStatus == WL_CONNECTED) {
    wifiStaConnected = true;

    if (!wifiStaWasConnected) {
      wifiStaWasConnected = true;
      wifiStaConnecting = false;
      staConnectedSinceMs = millis();

      char message[64];
      snprintf(message, sizeof(message), "STA connected; IP %s",
               WiFi.localIP().toString().c_str());
      addEvent("INFO", message);

      Serial.print(F("[Wi-Fi] STA connected. IP: "));
      Serial.println(WiFi.localIP());

      clearFault(FAULT_WIFI_STA, "Infrastructure Wi-Fi connected");
      requestLedTransition();
      captureBootCheckpoint("STA connected");
    }
    return;
  }

  wifiStaConnected = false;

  if (wifiStaWasConnected) {
    wifiStaWasConnected = false;
    lastStaConnectionDurationMs = millis() - staConnectedSinceMs;
    staDisconnectCount++;


    addEvent("WARN", "Infrastructure Wi-Fi disconnected");
    if (!wifiStaManuallyDisconnected) {
      setFault(FAULT_WIFI_STA, "WIFI", 2, "Configured infrastructure Wi-Fi disconnected");
    }

    Serial.println(F("[Wi-Fi] STA disconnected."));
    nextStaRetryMs = millis() + WIFI_RETRY_INTERVAL_MS;
  }

  if (wifiStaManuallyDisconnected || configuredStaSsid.length() == 0) {
    wifiStaConnecting = false;
    if (wifiStaManuallyDisconnected || configuredStaSsid.length() == 0) {
      clearFault(FAULT_WIFI_STA, "Infrastructure Wi-Fi is no longer expected to be connected");
    }
    return;
  }

  if (wifiStaConnecting) {
    if (millis() - staAttemptStartedMs >= WIFI_CONNECT_TIMEOUT_MS) {
      wifiStaConnecting = false;
      nextStaRetryMs = millis() + WIFI_RETRY_INTERVAL_MS;
      addEvent("WARN", "Infrastructure connection timed out");
      setFault(FAULT_WIFI_STA, "WIFI", 3, "Infrastructure Wi-Fi connection timed out");
      Serial.println(F("[Wi-Fi] Connection timed out; retry scheduled."));
    }
    return;
  }

  if (nextStaRetryMs != 0 && (int32_t)(millis() - nextStaRetryMs) >= 0) {
    startStationConnection(configuredStaSsid, configuredStaPassword, false);
  }
}

void serviceWiFiEventDiagnostics() {
  if (!wifiEventDiagnosticQueue) return;

  WiFiEventDiagnosticRecord record;
  while (xQueueReceive(wifiEventDiagnosticQueue, &record, 0) == pdTRUE) {
    const char *eventName = "WIFI_EVENT";
    const char *severity = "INFO";
    char detail[80];

    switch ((WiFiEvent_t)record.eventId) {
      case ARDUINO_EVENT_WIFI_AP_START: eventName = "AP_START"; break;
      case ARDUINO_EVENT_WIFI_AP_STOP: eventName = "AP_STOP"; severity = "WARN"; break;
      case ARDUINO_EVENT_WIFI_STA_START: eventName = "STA_START"; break;
      case ARDUINO_EVENT_WIFI_STA_STOP: eventName = "STA_STOP"; severity = "WARN"; break;
      case ARDUINO_EVENT_WIFI_STA_CONNECTED: eventName = "STA_CONNECTED"; break;
      case ARDUINO_EVENT_WIFI_STA_GOT_IP: eventName = "STA_GOT_IP"; break;
      case ARDUINO_EVENT_WIFI_STA_DISCONNECTED: eventName = "STA_DISCONNECTED"; severity = "WARN"; break;
      default: break;
    }

    if (record.eventId == (int32_t)ARDUINO_EVENT_WIFI_STA_DISCONNECTED) {
      snprintf(detail, sizeof(detail), "%s at %lu ms; reason=%ld",
               eventName, (unsigned long)record.uptimeMs,
               (long)record.disconnectReason);
    } else {
      snprintf(detail, sizeof(detail), "%s at %lu ms",
               eventName, (unsigned long)record.uptimeMs);
    }

    wifiEventDiagnosticProcessed++;
    wifiEventDiagnosticLastId = record.eventId;
    wifiEventDiagnosticLastUptimeMs = record.uptimeMs;
    snprintf(wifiEventDiagnosticLastName, sizeof(wifiEventDiagnosticLastName),
             "%s", eventName);
    addEvent(severity, detail);
    enqueueFaultEvent("WIFI", eventName, (uint16_t)record.eventId, detail);
  }
}

void recordMDNSLifecycleEvent(const char *severity, const char *eventName,
                              uint16_t code, const char *detail) {
  const char *safeSeverity = severity ? severity : "INFO";
  const char *safeEvent = eventName ? eventName : "EVENT";
  const char *safeDetail = detail ? detail : "mDNS event";

  mdnsLifecycleEventCount++;
  mdnsLastEventMs = millis();
  snprintf(mdnsLastEvent, sizeof(mdnsLastEvent), "%s", safeEvent);
  snprintf(mdnsLastEventDetail, sizeof(mdnsLastEventDetail), "%s", safeDetail);

  // Keep the event in the normal in-memory event history / diagnostic capture,
  // and independently queue it for persistent /diag/faults.csv logging.
  addEvent(safeSeverity, safeDetail);
  enqueueFaultEvent("MDNS", safeEvent, code, safeDetail);
}

void startMDNSIfNeeded() {
  const int8_t interfaceMask = (wifiApStarted ? 1 : 0) | (wifiStaConnected ? 2 : 0);

  char apIp[16];
  char staIp[16];
  snprintf(apIp, sizeof(apIp), "%s", wifiApStarted ? WiFi.softAPIP().toString().c_str() : "0.0.0.0");
  snprintf(staIp, sizeof(staIp), "%s", wifiStaConnected ? WiFi.localIP().toString().c_str() : "0.0.0.0");

  const bool interfaceSetChanged = (mdnsLastInterfaceMask != interfaceMask);
  const bool addressChanged = (strcmp(mdnsObservedApIp, apIp) != 0) ||
                              (strcmp(mdnsObservedStaIp, staIp) != 0);

  if (interfaceSetChanged || addressChanged) {
    const int8_t previousMask = mdnsLastInterfaceMask;
    snprintf(mdnsObservedApIp, sizeof(mdnsObservedApIp), "%s", apIp);
    snprintf(mdnsObservedStaIp, sizeof(mdnsObservedStaIp), "%s", staIp);
    mdnsLastInterfaceMask = interfaceMask;
    mdnsInterfaceChangeCount++;
    mdnsLastInterfaceChangeMs = millis();

    char detail[80];
    snprintf(detail, sizeof(detail),
             "Wi-Fi change mask %d->%d; AP=%s; STA=%s; responder retained",
             (int)previousMask, (int)interfaceMask, apIp, staIp);
    recordMDNSLifecycleEvent("INFO", "IF_CHANGE", (uint16_t)(interfaceMask + 1), detail);
  }

  // Do not tear down/recreate the global mDNS responder when AP/STA state or
  // addresses change. ESP-IDF mDNS has predefined STA/AP netifs; destroying the
  // responder here can interrupt both interfaces and discard service state.
  // Initialize once when at least one interface is available. Retry only if
  // initialization or HTTP service registration failed.
  if (interfaceMask == 0 || mdnsStarted) return;
  if (lastMdnsAttemptMs != 0 &&
      (uint32_t)(millis() - lastMdnsAttemptMs) < MDNS_RETRY_INTERVAL_MS) return;

  lastMdnsAttemptMs = millis();
  mdnsStartAttempts++;

  IPAddress apAddress = wifiApStarted ? WiFi.softAPIP() : IPAddress(0, 0, 0, 0);
  IPAddress staAddress = wifiStaConnected ? WiFi.localIP() : IPAddress(0, 0, 0, 0);
  snprintf(mdnsLastStartApIp, sizeof(mdnsLastStartApIp), "%s", apAddress.toString().c_str());
  snprintf(mdnsLastStartStaIp, sizeof(mdnsLastStartStaIp), "%s", staAddress.toString().c_str());
  mdnsLastStartInterfaceMask = interfaceMask;

  if (MDNS.begin(MDNS_HOSTNAME)) {
    const bool serviceAdded = MDNS.addService("http", "tcp", 80);
    mdnsLastServiceAddMs = millis();
    mdnsHttpServiceAdded = serviceAdded;

    if (serviceAdded) {
      mdnsStarted = true;
      mdnsStartSuccesses++;
      mdnsLastSuccessMs = millis();
      snprintf(mdnsLastResult, sizeof(mdnsLastResult),
               "responder initialized; HTTP service registration succeeded");

      char detail[80];
      snprintf(detail, sizeof(detail),
               "Responder initialized; mask=%d; AP=%s; STA=%s; HTTP service added",
               (int)interfaceMask, mdnsLastStartApIp, mdnsLastStartStaIp);
      recordMDNSLifecycleEvent("INFO", "START_OK", 0, detail);
      Serial.printf("[mDNS] Initialized; hostname=%s.local; mask=%d; AP=%s; STA=%s; HTTP service added.\n",
                    MDNS_HOSTNAME, (int)interfaceMask,
                    mdnsLastStartApIp, mdnsLastStartStaIp);
    } else {
      mdnsServiceAddFailures++;
      mdnsStartFailures++;
      mdnsStarted = false;
      snprintf(mdnsLastResult, sizeof(mdnsLastResult),
               "MDNS.begin succeeded but HTTP service registration failed");
      MDNS.end();

      char detail[80];
      snprintf(detail, sizeof(detail),
               "HTTP service registration failed; mask=%d; AP=%s; STA=%s",
               (int)interfaceMask, mdnsLastStartApIp, mdnsLastStartStaIp);
      recordMDNSLifecycleEvent("ERROR", "SERVICE_FAIL", 1, detail);
      Serial.printf("[mDNS] HTTP service registration failed; retry in %lu ms.\n",
                    (unsigned long)MDNS_RETRY_INTERVAL_MS);
    }
  } else {
    mdnsStartFailures++;
    mdnsHttpServiceAdded = false;
    MDNS.end();
    snprintf(mdnsLastResult, sizeof(mdnsLastResult), "MDNS.begin returned false");

    char detail[80];
    snprintf(detail, sizeof(detail),
             "MDNS.begin failed; mask=%d; AP=%s; STA=%s",
             (int)interfaceMask, mdnsLastStartApIp, mdnsLastStartStaIp);
    recordMDNSLifecycleEvent("WARN", "START_FAIL", 2, detail);
    Serial.printf("[mDNS] Start failed; retry in %lu ms.\n",
                  (unsigned long)MDNS_RETRY_INTERVAL_MS);
  }
}

void restartMDNS(const char *reason) {
  const char *restartReason = reason ? reason : "manual restart";
  if (mdnsStarted) MDNS.end();
  mdnsStarted = false;
  mdnsHttpServiceAdded = false;
  mdnsRestartCount++;
  lastMdnsAttemptMs = 0;
  snprintf(mdnsLastRestartReason, sizeof(mdnsLastRestartReason), "%s", restartReason);
  snprintf(mdnsLastResult, sizeof(mdnsLastResult), "restart requested");

  char detail[80];
  snprintf(detail, sizeof(detail), "Restart requested: %.55s", restartReason);
  recordMDNSLifecycleEvent("INFO", "RESTART", 0, detail);
  startMDNSIfNeeded();
}

void printMDNSStatus() {
  int8_t mask = (wifiApStarted ? 1 : 0) | (wifiStaConnected ? 2 : 0);
  Serial.println();
  Serial.println(F("mDNS STATUS / DIAGNOSTICS"));
  Serial.println(F("-------------------------"));
  Serial.printf("Hostname:                    %s.local\n", MDNS_HOSTNAME);
  Serial.printf("Known issue:                 YES - intermittent hostname resolution\n");
  Serial.printf("Responder initialized:       %s\n", mdnsStarted ? "YES" : "NO");
  Serial.printf("HTTP service registered:     %s\n", mdnsHttpServiceAdded ? "YES" : "NO");
  Serial.printf("Build mDNS netifs:           AP=%s; STA=%s\n",
                MDNS_AP_NETIF_ENABLED ? "ENABLED" : "DISABLED",
                MDNS_STA_NETIF_ENABLED ? "ENABLED" : "DISABLED");
  Serial.printf("Current interface mask:      %d (AP=1, STA=2)\n", (int)mask);
  Serial.printf("AP interface:                %s (%s)\n", wifiApStarted ? "UP" : "DOWN", WiFi.softAPIP().toString().c_str());
  Serial.printf("STA interface:               %s (%s)\n", wifiStaConnected ? "UP" : "DOWN", wifiStaConnected ? WiFi.localIP().toString().c_str() : "0.0.0.0");
  Serial.printf("Last start interface mask:   %d\n", (int)mdnsLastStartInterfaceMask);
  Serial.printf("Last start AP address:       %s\n", mdnsLastStartApIp);
  Serial.printf("Last start STA address:      %s\n", mdnsLastStartStaIp);
  Serial.printf("Start attempts/success/fail: %lu / %lu / %lu\n",
                (unsigned long)mdnsStartAttempts,
                (unsigned long)mdnsStartSuccesses,
                (unsigned long)mdnsStartFailures);
  Serial.printf("HTTP service add failures:  %lu\n", (unsigned long)mdnsServiceAddFailures);
  Serial.printf("Last service-add attempt:      %lu ms uptime\n", (unsigned long)mdnsLastServiceAddMs);
  Serial.printf("Interface changes:           %lu\n", (unsigned long)mdnsInterfaceChangeCount);
  Serial.printf("Manual restarts:             %lu\n", (unsigned long)mdnsRestartCount);
  Serial.printf("Last interface change:       %lu ms uptime\n", (unsigned long)mdnsLastInterfaceChangeMs);
  Serial.printf("Auto restart on Wi-Fi change: DISABLED\n");
  Serial.printf("Wi-Fi events processed/drop: %lu / %lu\n", (unsigned long)wifiEventDiagnosticProcessed, (unsigned long)wifiEventDiagnosticDrops);
  Serial.printf("Last Wi-Fi event:             %s (%lu ms uptime)\n", wifiEventDiagnosticLastName, (unsigned long)wifiEventDiagnosticLastUptimeMs);
  Serial.printf("Lifecycle events:            %lu\n", (unsigned long)mdnsLifecycleEventCount);
  Serial.printf("Last event:                  %s (%lu ms uptime)\n",
                mdnsLastEvent, (unsigned long)mdnsLastEventMs);
  Serial.printf("Last event detail:           %s\n", mdnsLastEventDetail);
  Serial.printf("Last result:                 %s\n", mdnsLastResult);
  Serial.printf("Last restart reason:         %s\n", mdnsLastRestartReason);
  Serial.printf("Last successful start:       %lu ms uptime\n", (unsigned long)mdnsLastSuccessMs);
  Serial.printf("Last start attempt:           %lu ms uptime\n", (unsigned long)lastMdnsAttemptMs);
  Serial.println(F("Query reception counters:    NOT EXPOSED by public Arduino mDNS API"));
  Serial.println(F("Response transmission count: NOT EXPOSED by public Arduino mDNS API"));
  Serial.println(F("Runtime hostname resolution: NOT VERIFIED"));
  Serial.println(F("Lifecycle events are queued to /diag/faults.csv when SD is available."));
  Serial.println();
}

void printWebStatus() {
  Serial.println();
  Serial.println(F("WEB SERVER STATUS"));
  Serial.println(F("-----------------"));
  Serial.printf("HTTP server:          %s\n", webServerStarted ? "RUNNING" : "STOPPED");
  Serial.printf("Port:                 80\n");
  Serial.printf("Requests:             %lu\n", (unsigned long)httpRequests);
  Serial.printf("Last route/status:    %s / %u\n", httpLastRoute, httpLastStatusCode);
  Serial.printf("Last/max handler:     %lu / %lu us\n", (unsigned long)httpLastDurationUs, (unsigned long)httpMaxDurationUs);
  Serial.printf("Root requests/body:   %lu / %lu B; status %u\n",
                (unsigned long)httpRootRequests, (unsigned long)httpRootLastBodyBytes,
                (unsigned)httpRootLastStatusCode);
  Serial.printf("Root header write:    %lu/%lu B in %lu us; max %lu us\n",
                (unsigned long)httpRootLastHeaderAcceptedBytes,
                (unsigned long)httpRootLastHeaderRequestedBytes,
                (unsigned long)httpRootLastHeaderWriteUs,
                (unsigned long)httpRootMaxHeaderWriteUs);
  Serial.printf("Root body write:      %lu/%lu B in %lu us; max %lu us; %lu calls\n",
                (unsigned long)httpRootLastBodyAcceptedBytes,
                (unsigned long)httpRootLastBodyRequestedBytes,
                (unsigned long)httpRootLastBodyWriteUs,
                (unsigned long)httpRootMaxBodyWriteUs,
                (unsigned long)httpRootLastWriteCalls);
  Serial.printf("Root build/send:      %lu / %lu us\n",
                (unsigned long)httpRootLastBuildUs, (unsigned long)httpRootLastSendUs);
  Serial.printf("Loop last/max:        %lu / %lu us; max gap %lu us\n",
                (unsigned long)loopLastDurationUs, (unsigned long)loopMaxDurationUs,
                (unsigned long)loopMaxGapUs);
  Serial.printf("Transfer active:      %s\n", webTransferActive ? "YES" : "NO");
  Serial.printf("Transfer:             %s\n", webTransferName);
  Serial.printf("Transfers/failures:   %lu / %lu\n", (unsigned long)webTransferCount, (unsigned long)webTransferFailures);
  Serial.printf("Last transfer time:   %lu ms\n", (unsigned long)webTransferLastDurationMs);
  Serial.printf("Server restarts:      %lu\n", (unsigned long)webServerRestartCount);
  Serial.printf("Deferred serial cmds: %u queued; %lu accepted; %lu rejected; %lu executed\n",
                serialDeferredCount, (unsigned long)serialDeferredAccepted,
                (unsigned long)serialDeferredRejected, (unsigned long)serialDeferredExecuted);
  Serial.println();
}

void restartWebServer() {
  if (webTransferActive) {
    Serial.println(F("[WEB] Restart deferred: an HTTP transfer is active."));
    return;
  }
  server.stop();
  webServerStarted = false;
  delay(5);
  server.begin();
  webServerStarted = true;
  webServerRestartCount++;
  addEvent("INFO", "HTTP server restarted by operator");
  Serial.println(F("[WEB] HTTP server restarted; Wi-Fi, mDNS, SD, and CAN were not restarted."));
}

void serviceCooperativeTransfer() {
  // Arduino WebServer still owns this request synchronously; this is cooperative
  // chunking, not a second concurrent HTTP worker. Servicing bounded operations
  // between chunks prevents serial and subsystem-maintenance starvation.
  serviceSerial();
  updateWiFiState();
  serviceWiFiScan();
  updateCANState();
  serviceCANTx();
  startMDNSIfNeeded();
  serviceFaultLog();
  serviceDiagnosticCapture();
  serviceDiagnosticTests();
  updateLed();
  delay(1);
}

bool streamFileCooperatively(File &file, const char *contentType, size_t expectedBytes) {
  static const size_t CHUNK_BYTES = 4096;
  uint8_t buffer[CHUNK_BYTES];
  size_t totalSent = 0;
  webTransferActive = true;
  webTransferStartedMs = millis();
  webTransferStartedUs = micros();
  snprintf(webTransferName, sizeof(webTransferName), "SD file transfer");
  webTransferCount++;

  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, contentType, "");

  NetworkClient &client = server.client();
  while (file.available() && client.connected()) {
    size_t count = file.read(buffer, sizeof(buffer));
    if (count == 0) break;
    server.sendContent((const char *)buffer, count);
    totalSent += count;
    serviceCooperativeTransfer();
  }
  server.sendContent(""); // Terminate the HTTP chunked response.

  bool complete = (totalSent == expectedBytes);
  if (!complete) webTransferFailures++;
  webTransferLastDurationMs = millis() - webTransferStartedMs;
  webTransferDurationCurrentLoopUs += micros() - webTransferStartedUs;
  webTransferActive = false;
  snprintf(webTransferName, sizeof(webTransferName), "none");
  return complete;
}

void startWiFiScan() {
  if (wifiScanInProgress) {
    Serial.println(F("[Wi-Fi] A scan is already in progress."));
    return;
  }

  Serial.println(F("[Wi-Fi] Starting asynchronous network scan..."));
  Serial.println(F("[Wi-Fi] Scan is asynchronous; the main loop continues, though Wi-Fi response may briefly slow."));

  int16_t result = WiFi.scanNetworks(true, true);
  if (result == WIFI_SCAN_RUNNING) {
    wifiScanInProgress = true;
    return;
  }

  if (result == WIFI_SCAN_FAILED) {
    Serial.println(F("[Wi-Fi] Scan could not be started."));
    WiFi.scanDelete();
    return;
  }

  printWiFiScanResults(result);
  WiFi.scanDelete();
}

void serviceWiFiScan() {
  if (!wifiScanInProgress) return;

  int16_t result = WiFi.scanComplete();
  if (result == WIFI_SCAN_RUNNING) return;

  wifiScanInProgress = false;
  if (result == WIFI_SCAN_FAILED) {
    Serial.println(F("[Wi-Fi] Scan failed."));
    WiFi.scanDelete();
    return;
  }

  printWiFiScanResults(result);
  WiFi.scanDelete();
}

void printWiFiScanResults(int16_t count) {
  Serial.println();
  Serial.println(F("WI-FI SCAN RESULTS"));
  Serial.println(F("------------------"));

  if (count <= 0) {
    Serial.println(F("No networks found."));
    Serial.println();
    return;
  }

  Serial.print(F("Networks found: "));
  Serial.println(count);
  Serial.println(F("#  RSSI(dBm)  CH  SECURITY  SSID"));
  Serial.println(F("-----------------------------------------------"));

  for (int16_t i = 0; i < count; ++i) {
    Serial.print(i + 1);
    Serial.print(F("  "));
    Serial.print(WiFi.RSSI(i));
    Serial.print(F("       "));
    Serial.print(WiFi.channel(i));
    Serial.print(F("   "));
    Serial.print(WiFi.encryptionType(i) == WIFI_AUTH_OPEN ? F("OPEN") : F("SECURED"));
    Serial.print(F("    "));
    String ssid = WiFi.SSID(i);
    Serial.println(ssid.length() ? ssid : String("<hidden SSID>"));
  }
  Serial.println();
}

void printWiFiStatus() {
  Serial.println();
  Serial.println(F("WI-FI STATUS"));
  Serial.println(F("------------"));
  Serial.print(F("Mode:                 "));
  Serial.println(F("AP+STA"));
  Serial.print(F("AP running:           "));
  Serial.println(wifiApStarted ? F("YES") : F("NO"));
  Serial.print(F("AP SSID:              "));
  Serial.println(WIFI_AP_SSID);
  Serial.print(F("AP IP:                "));
  Serial.println(WiFi.softAPIP());
  Serial.print(F("AP clients:           "));
  Serial.println(WiFi.softAPgetStationNum());
  Serial.print(F("AP MAC:               "));
  Serial.println(systemInfo.apMac);
  Serial.print(F("STA configured:       "));
  Serial.println(configuredStaSsid.length() ? F("YES") : F("NO"));
  Serial.print(F("STA SSID:             "));
  Serial.println(configuredStaSsid.length() ? configuredStaSsid : String("(not configured)"));
  Serial.print(F("STA state:            "));
  if (wifiStaConnected) Serial.println(F("CONNECTED"));
  else if (wifiStaConnecting) Serial.println(F("CONNECTING"));
  else if (wifiStaManuallyDisconnected) Serial.println(F("MANUALLY DISCONNECTED"));
  else if (configuredStaSsid.length() == 0) Serial.println(F("NOT CONFIGURED"));
  else Serial.println(F("DISCONNECTED"));
  Serial.print(F("STA IP:               "));
  Serial.println(wifiStaConnected ? WiFi.localIP().toString() : String("0.0.0.0"));
  Serial.print(F("STA RSSI:             "));
  if (wifiStaConnected) {
    Serial.print(WiFi.RSSI());
    Serial.println(F(" dBm"));
  } else {
    Serial.println(F("N/A"));
  }
  Serial.print(F("STA MAC:              "));
  Serial.println(systemInfo.staMac);
  Serial.print(F("STA attempts:         "));
  Serial.println(staConnectAttempts);
  Serial.print(F("STA disconnects:      "));
  Serial.println(staDisconnectCount);
  Serial.print(F("Last disconnect code: "));
  Serial.println(lastStaDisconnectReason);
  Serial.print(F("mDNS:                 "));
  Serial.println(mdnsStarted ? F("INITIALIZED (runtime unverified)") : F("NOT INITIALIZED"));
  Serial.print(F("mDNS attempts/fails:  ")); Serial.print(mdnsStartAttempts); Serial.print(F(" / ")); Serial.println(mdnsStartFailures);
  Serial.print(F("Hostname:             http://"));
  Serial.print(MDNS_HOSTNAME);
  Serial.println(F(".local/"));
  Serial.println();
}

// -----------------------------------------------------------------------------
// SD initialization and information
// -----------------------------------------------------------------------------

void initializeSDCard() {
  sdMountAttempts++;

  Serial.println(F("[SD] Starting SPI and mounting card..."));
  SPI.begin(SD_SCK_PIN, SD_MISO_PIN, SD_MOSI_PIN, SD_CS_PIN);

  if (SD.begin(SD_CS_PIN, SPI, SD_SPI_FREQUENCY)) {
    sdReady = true;
    clearFault(FAULT_SD_MOUNT, "SD card mounted successfully");
    addEvent("INFO", "SD card mounted");
    Serial.println(F("[SD] Mount: PASS"));
    refreshSDInformation();

    if (!SD.exists(SD_TEST_DIRECTORY)) {
      if (SD.mkdir(SD_TEST_DIRECTORY)) {
        Serial.println(F("[SD] Created /diag directory."));
      } else {
        setFault(FAULT_SD_LOG, "SD", 2, "Could not create SD diagnostic directory");
        addEvent("WARN", "Could not create SD diagnostic directory");
        Serial.println(F("[SD] WARNING: Could not create /diag directory."));
      }
    }

    runSDTest();
  } else {
    sdReady = false;
    sdCardTypeText = "Unavailable";
    sdCardCapacityBytes = 0;
    sdTotalBytes = 0;
    sdUsedBytes = 0;
    sdMountFailures++;
    sdLastResult = "Card mount failed";
    setFault(FAULT_SD_MOUNT, "SD", 1, "SD card mount failed");
    addEvent("ERROR", "SD mount failed");
    Serial.println(F("[SD] Mount: FAIL"));
    Serial.println(F("[SD] Check card insertion, format, and pinout."));
  }
}

void remountSDCard() {
  if (canLoggingActive || canLoggingStopping || canLogRotating) {
    Serial.println(F("[SD] Remount refused while CAN capture is active or draining."));
    return;
  }
  if (sdOperationActive || sdTestRunning) {
    Serial.println(F("[SD] Cannot remount while another SD operation is active."));
    return;
  }

  Serial.println(F("[SD] Unmounting and retrying card initialization..."));
  if (isFaultActive(FAULT_SD_MOUNT)) {
    enqueueFaultEvent("SD", "RECOVERY_ATTEMPT", activeFaults[FAULT_SD_MOUNT].code,
                      "Manual SD remount requested");
  }
  if (isFaultActive(FAULT_SD_TEST)) {
    enqueueFaultEvent("SD", "RECOVERY_ATTEMPT", activeFaults[FAULT_SD_TEST].code,
                      "Manual SD verification retry requested");
  }
  if (isFaultActive(FAULT_SD_LOG)) {
    enqueueFaultEvent("SD", "RECOVERY_ATTEMPT", activeFaults[FAULT_SD_LOG].code,
                      "Manual SD fault-log recovery requested");
  }
  SD.end();
  sdReady = false;
  sdCardTypeText = "Unavailable";
  sdTestPassed = false;
  faultLogReady = false;
  sdCardCapacityBytes = 0;
  sdTotalBytes = 0;
  sdUsedBytes = 0;

  initializeSDCard();
  serviceFaultLog();
  Serial.println(sdReady && sdTestPassed ? F("[SD] Remount and verification: PASS")
                                         : F("[SD] Remount and verification: FAIL"));
}

void refreshSDInformation(StatusJsonTimings *timings) {
  if (!sdReady) return;

  uint32_t operationStartUs = micros();
  uint8_t cardType = SD.cardType();
  if (timings) timings->sdCardTypeUs = micros() - operationStartUs;

  switch (cardType) {
    case CARD_MMC:  sdCardTypeText = "MMC"; break;
    case CARD_SD:   sdCardTypeText = "SDSC"; break;
    case CARD_SDHC: sdCardTypeText = "SDHC/SDXC"; break;
    case CARD_NONE: sdCardTypeText = "No card"; break;
    default:        sdCardTypeText = "Unknown"; break;
  }

  operationStartUs = micros();
  sdCardCapacityBytes = SD.cardSize();
  if (timings) timings->sdCardSizeUs = micros() - operationStartUs;

  operationStartUs = micros();
  sdTotalBytes = SD.totalBytes();
  if (timings) timings->sdTotalBytesUs = micros() - operationStartUs;

  operationStartUs = micros();
  sdUsedBytes = SD.usedBytes();
  if (timings) timings->sdUsedBytesUs = micros() - operationStartUs;
}

// Filesystem capacity is fixed for the mounted volume. Only used space needs
// refreshing after operations that create or extend files.
void refreshSDUsageInformation() {
  if (!sdReady) return;
  sdUsedBytes = SD.usedBytes();
}

// -----------------------------------------------------------------------------
// SD write/append/readback diagnostic
// -----------------------------------------------------------------------------

bool runSDTest() {
  if (canLoggingActive || canLoggingStopping || canLogRotating) {
    Serial.println(F("[SD TEST] Refused while CAN capture is active or draining."));
    return false;
  }
  if (sdOperationActive) {
    Serial.println(F("[SD TEST] Cannot run while another SD operation is active."));
    return false;
  }
  if (!sdReady) {
    sdTestPassed = false;
    sdLastResult = "SD card is not mounted";
    addEvent("ERROR", "SD test requested while card unavailable");
    Serial.println(F("[SD TEST] Cannot run: SD is not mounted."));
    return false;
  }

  if (sdTestRunning) {
    Serial.println(F("[SD TEST] Test already in progress."));
    return false;
  }

  sdTestRunning = true;
  sdTestCount++;
  uint32_t testStartMs = millis();

  char firstRecord[96];
  char secondRecord[96];

  snprintf(firstRecord, sizeof(firstRecord),
           "SD-CANbus-Logger %s - TEST %lu - WRITE PASS",
           FIRMWARE_VERSION, (unsigned long)sdTestCount);
  snprintf(secondRecord, sizeof(secondRecord),
           "SD-CANbus-Logger %s - TEST %lu - APPEND PASS",
           FIRMWARE_VERSION, (unsigned long)sdTestCount);

  Serial.println();
  Serial.println(F("[SD TEST] Starting write/append/readback verification..."));

  auto failTest = [&](const char *reason) -> bool {
    sdTestPassed = false;
    sdLastResult = reason;
    sdTestDurationMs = millis() - testStartMs;
    sdTestRunning = false;
    refreshSDUsageInformation();
    setFault(FAULT_SD_TEST, "SD", 2, reason);
    addEvent("ERROR", reason);
    Serial.print(F("[SD TEST] FAIL: "));
    Serial.println(reason);
    return false;
  };

  if (SD.exists(SD_TEST_FILE) && !SD.remove(SD_TEST_FILE)) {
    return failTest("Could not remove previous test file");
  }

  // First write.
  uint32_t operationStartMs = millis();
  File file = SD.open(SD_TEST_FILE, FILE_WRITE);
  if (!file) {
    sdWriteFailures++;
    return failTest("Open for write failed");
  }

  size_t firstBytes = file.println(firstRecord);
  file.flush();
  file.close();

  sdLastWriteDurationMs = millis() - operationStartMs;
  sdWriteOperations++;
  sdTotalWriteDurationMs += sdLastWriteDurationMs;
  if (sdLastWriteDurationMs > sdMaxWriteDurationMs) {
    sdMaxWriteDurationMs = sdLastWriteDurationMs;
  }
  recordDiagnostic(DIAG_ID_SD_WRITE_DURATION_MS, DIAG_TYPE_U32,
                   sdLastWriteDurationMs, sdWriteOperations);

  if (firstBytes == 0) {
    sdWriteFailures++;
    return failTest("Initial write failed");
  }

  // Append second record.
  operationStartMs = millis();
  file = SD.open(SD_TEST_FILE, FILE_APPEND);
  if (!file) {
    sdWriteFailures++;
    return failTest("Open for append failed");
  }

  size_t secondBytes = file.println(secondRecord);
  file.flush();
  file.close();

  uint32_t appendDurationMs = millis() - operationStartMs;
  sdLastWriteDurationMs = appendDurationMs;
  sdWriteOperations++;
  sdTotalWriteDurationMs += appendDurationMs;
  if (appendDurationMs > sdMaxWriteDurationMs) {
    sdMaxWriteDurationMs = appendDurationMs;
  }
  recordDiagnostic(DIAG_ID_SD_WRITE_DURATION_MS, DIAG_TYPE_U32,
                   appendDurationMs, sdWriteOperations);

  if (secondBytes == 0) {
    sdWriteFailures++;
    return failTest("Append failed");
  }

  // Read and verify both records.
  operationStartMs = millis();
  file = SD.open(SD_TEST_FILE, FILE_READ);
  if (!file) {
    sdReadFailures++;
    return failTest("Open for read failed");
  }

  String contents;
  contents.reserve(256);

  while (file.available()) {
    contents += (char)file.read();
    if (contents.length() > 512) break;
  }
  file.close();

  sdLastReadDurationMs = millis() - operationStartMs;
  sdReadOperations++;
  sdTotalReadDurationMs += sdLastReadDurationMs;
  if (sdLastReadDurationMs > sdMaxReadDurationMs) {
    sdMaxReadDurationMs = sdLastReadDurationMs;
  }
  recordDiagnostic(DIAG_ID_SD_READ_DURATION_MS, DIAG_TYPE_U32,
                   sdLastReadDurationMs, sdReadOperations);

  bool firstFound = contents.indexOf(firstRecord) >= 0;
  bool secondFound = contents.indexOf(secondRecord) >= 0;

  sdTestDurationMs = millis() - testStartMs;
  sdTestPassed = firstFound && secondFound;
  sdTestRunning = false;

  if (sdTestPassed) {
    sdLastResult = "PASS - write, append, readback verified";
    clearFault(FAULT_SD_TEST, "SD write/append/readback test passed");
    requestLedTransition();
    addEvent("INFO", "SD write/append/readback test passed");
    Serial.println(F("[SD TEST] Initial write: PASS"));
    Serial.println(F("[SD TEST] Append:        PASS"));
    Serial.println(F("[SD TEST] Readback:      PASS"));
  } else {
    sdLastResult = "FAIL - readback content mismatch";
    setFault(FAULT_SD_TEST, "SD", 2, "SD readback content mismatch");
    addEvent("ERROR", "SD readback content mismatch");
    Serial.println(F("[SD TEST] FAIL: readback content mismatch."));
    Serial.println(contents);
  }

  refreshSDUsageInformation();

  Serial.print(F("[SD TEST] Duration: "));
  Serial.print(sdTestDurationMs);
  Serial.println(F(" ms"));

  Serial.print(F("[SD TEST] File size: "));
  File checkFile = SD.open(SD_TEST_FILE, FILE_READ);
  if (checkFile) {
    Serial.print(checkFile.size());
    Serial.println(F(" bytes"));
    checkFile.close();
  } else {
    Serial.println(F("unavailable"));
  }

  Serial.print(F("[SD TEST] Result: "));
  Serial.println(sdTestPassed ? F("PASS") : F("FAIL"));
  Serial.println();

  return sdTestPassed;
}

// -----------------------------------------------------------------------------
// V10 hardware diagnostic test framework
// -----------------------------------------------------------------------------

void printDiagnosticTestResult(uint8_t index) {
  if (index >= DIAG_TEST_COUNT) return;
  const DiagnosticTestResult &test = diagnosticTests[index];
  Serial.printf("[DIAG] %-13s state=%s result=%s",
                test.id, test.state, test.result);
  if (test.durationMs) Serial.printf(" duration=%lu ms", (unsigned long)test.durationMs);
  Serial.printf(" detail=%s\n", test.detail);
}

void printDiagnosticTests() {
  Serial.println();
  Serial.println(F("HARDWARE DIAGNOSTIC TESTS"));
  Serial.println(F("-------------------------"));
  for (uint8_t i = 0; i < DIAG_TEST_COUNT; ++i) printDiagnosticTestResult(i);
  if (diagnosticTestActive >= 0) {
    Serial.printf("[DIAG] Active test: %s\n", diagnosticTests[diagnosticTestActive].id);
  } else if (diagnosticLedAwaitingConfirmation) {
    Serial.println(F("[DIAG] LED visual check is awaiting operator confirmation."));
  } else {
    Serial.println(F("[DIAG] No test running."));
  }
}

bool startDiagnosticTest(const char *testId) {
  if (!testId || !*testId) {
    Serial.println(F("[DIAG] Specify led, sd, can, or wifi."));
    return false;
  }
  if (diagnosticTestActive >= 0 || diagnosticLedAwaitingConfirmation) {
    Serial.println(F("[DIAG] Another test is active or awaiting confirmation."));
    return false;
  }

  int8_t index = -1;
  for (uint8_t i = 0; i < DIAG_TEST_COUNT; ++i) {
    if (!strcmp(testId, diagnosticTests[i].id)) {
      index = (int8_t)i;
      break;
    }
  }
  if (index < 0) {
    Serial.println(F("[DIAG] Unknown test. Use diag list."));
    return false;
  }

  DiagnosticTestResult &test = diagnosticTests[index];
  snprintf(test.state, sizeof(test.state), "RUNNING");
  snprintf(test.result, sizeof(test.result), "NOT TESTED");
  snprintf(test.detail, sizeof(test.detail), "Test in progress");
  test.lastRunMs = millis();
  test.durationMs = 0;
  diagnosticTestStartedMs = millis();
  diagnosticTestActive = index;
  addEvent("INFO", "Hardware diagnostic test started");

  Serial.printf("[DIAG] Starting %s...\n", test.id);

  if (index == DIAG_TEST_LED) {
    if (!ledInitialized) {
      snprintf(test.state, sizeof(test.state), "COMPLETE");
      snprintf(test.result, sizeof(test.result), "FAIL");
      snprintf(test.detail, sizeof(test.detail), "LED driver is not initialized");
      test.durationMs = millis() - diagnosticTestStartedMs;
      diagnosticTestActive = -1;
      printDiagnosticTestResult(index);
      return true;
    }
    diagnosticLedActive = true;
    diagnosticLedAwaitingConfirmation = false;
    diagnosticLedPhase = 0;
    setLedColor(32, 0, 0);
    diagnosticLedNextMs = millis() + DIAGNOSTIC_LED_PHASE_MS;
    snprintf(test.detail, sizeof(test.detail), "Observe three red, three green, and three blue pulses; then confirm pass or fail");
    return true;
  }

  if (index == DIAG_TEST_SD) {
    // A deliberate resource conflict is not evidence of SD hardware failure.
    if (canLoggingActive || canLoggingStopping || canLogRotating || sdOperationActive || sdTestRunning) {
      snprintf(test.state, sizeof(test.state), "COMPLETE");
      snprintf(test.result, sizeof(test.result), "WARN");
      snprintf(test.detail, sizeof(test.detail), "%s",
               (canLoggingActive || canLoggingStopping || canLogRotating) ?
               "Not run: CAN capture is active or draining" :
               "Not run: another SD operation is active");
      test.durationMs = millis() - diagnosticTestStartedMs;
      diagnosticTestActive = -1;
      printDiagnosticTestResult(index);
      return true;
    }
    // Reuse the established SD verification routine and its existing safety
    // interlocks. This operation is synchronous, as the V08e sdtest is.
    bool passed = runSDTest();
    snprintf(test.state, sizeof(test.state), "COMPLETE");
    snprintf(test.result, sizeof(test.result), "%s", passed ? "PASS" : "FAIL");
    snprintf(test.detail, sizeof(test.detail), "%s",
             passed ? "Write, append, and readback verified" : sdLastResult.c_str());
    test.durationMs = millis() - diagnosticTestStartedMs;
    diagnosticTestActive = -1;
    addEvent(passed ? "INFO" : "ERROR", "SD hardware diagnostic completed");
    printDiagnosticTestResult(index);
    return true;
  }

  if (index == DIAG_TEST_CAN) {
    if (!canInitialized) {
      snprintf(test.state, sizeof(test.state), "COMPLETE");
      snprintf(test.result, sizeof(test.result), "FAIL");
      snprintf(test.detail, sizeof(test.detail), "TWAI controller is not initialized");
      test.durationMs = millis() - diagnosticTestStartedMs;
      diagnosticTestActive = -1;
      printDiagnosticTestResult(index);
      return true;
    }
    diagnosticCanStartFrames = canFramesReceived;
    diagnosticCanStartMs = millis();
    snprintf(test.detail, sizeof(test.detail), "Observing CAN receive activity for 5 seconds");
    return true;
  }

  if (index == DIAG_TEST_WIFI) {
    bool apOk = wifiApStarted && WiFi.softAPIP() != IPAddress(0, 0, 0, 0);
    bool staExpected = configuredStaSsid.length() > 0 && !wifiStaManuallyDisconnected;
    bool staOk = wifiStaConnected && WiFi.status() == WL_CONNECTED;
    const char *verdict = !apOk ? "FAIL" : (staExpected && !staOk ? "WARN" : "PASS");
    snprintf(test.state, sizeof(test.state), "COMPLETE");
    snprintf(test.result, sizeof(test.result), "%s", verdict);
    if (!apOk) {
      snprintf(test.detail, sizeof(test.detail), "Access point is not operational");
    } else if (staExpected && !staOk) {
      snprintf(test.detail, sizeof(test.detail), "AP operational; configured infrastructure STA is not connected");
    } else if (staOk) {
      snprintf(test.detail, sizeof(test.detail), "AP and infrastructure STA are connected");
    } else {
      snprintf(test.detail, sizeof(test.detail), "AP operational; no infrastructure STA connection is configured/expected");
    }
    test.durationMs = millis() - diagnosticTestStartedMs;
    diagnosticTestActive = -1;
    addEvent(!strcmp(verdict, "FAIL") ? "ERROR" :
             (!strcmp(verdict, "WARN") ? "WARN" : "INFO"),
             "Wi-Fi diagnostic completed");
    printDiagnosticTestResult(index);
    return true;
  }

  diagnosticTestActive = -1;
  return false;
}

void serviceDiagnosticTests() {
  if (diagnosticTestActive == DIAG_TEST_CAN) {
    if ((uint32_t)(millis() - diagnosticCanStartMs) >= 5000) {
      DiagnosticTestResult &test = diagnosticTests[DIAG_TEST_CAN];
      uint32_t frames = canFramesReceived - diagnosticCanStartFrames;
      snprintf(test.state, sizeof(test.state), "COMPLETE");
      snprintf(test.result, sizeof(test.result), "%s", frames ? "PASS" : "WARN");
      if (frames) {
        snprintf(test.detail, sizeof(test.detail),
                 "%lu frames received during 5-second observation",
                 (unsigned long)frames);
      } else {
        snprintf(test.detail, sizeof(test.detail),
                 "No frames observed; silence alone does not prove a CAN hardware fault");
      }
      test.durationMs = millis() - diagnosticTestStartedMs;
      diagnosticTestActive = -1;
      addEvent(frames ? "INFO" : "WARN", "CAN activity diagnostic completed");
      printDiagnosticTestResult(DIAG_TEST_CAN);
    }
  }

  if (diagnosticLedActive && (int32_t)(millis() - diagnosticLedNextMs) >= 0) {
    diagnosticLedPhase++;
    if (diagnosticLedPhase >= 18) {
      setLedColor(0, 0, 0);
      diagnosticLedActive = false;
      diagnosticLedAwaitingConfirmation = true;
      DiagnosticTestResult &test = diagnosticTests[DIAG_TEST_LED];
      snprintf(test.state, sizeof(test.state), "AWAITING_CONFIRMATION");
      snprintf(test.result, sizeof(test.result), "NOT TESTED");
      snprintf(test.detail, sizeof(test.detail), "Three red, three green, and three blue pulses displayed; operator confirmation required");
      test.durationMs = millis() - diagnosticTestStartedMs;
      Serial.println(F("[DIAG] LED RGB sequence complete. Inspect red, green, and blue pulses, then enter: diag confirm pass|fail"));
      return;
    }
    uint8_t colorPhase = diagnosticLedPhase / 6;
    bool colorOn = (diagnosticLedPhase % 2) == 0;
    uint8_t level = colorOn ? 32 : 0;
    if (colorPhase == 0) setLedColor(level, 0, 0);
    else if (colorPhase == 1) setLedColor(0, level, 0);
    else setLedColor(0, 0, level);
    diagnosticLedNextMs = millis() + DIAGNOSTIC_LED_PHASE_MS;
  }
}

String makeDiagnosticsJson() {
  String json;
  json.reserve(900);
  json = "{\"active\":";
  if (diagnosticTestActive >= 0) {
    json += "\""; json += diagnosticTests[diagnosticTestActive].id; json += "\"";
  } else if (diagnosticLedAwaitingConfirmation) {
    json += "\"led_confirmation\"";
  } else {
    json += "null";
  }
  json += ",\"tests\":[";
  for (uint8_t i = 0; i < DIAG_TEST_COUNT; ++i) {
    if (i) json += ",";
    const DiagnosticTestResult &test = diagnosticTests[i];
    json += "{\"id\":\""; json += test.id;
    json += "\",\"name\":\""; json += jsonEscape(String(test.name));
    json += "\",\"state\":\""; json += test.state;
    json += "\",\"result\":\""; json += test.result;
    json += "\",\"detail\":\""; json += jsonEscape(String(test.detail));
    json += "\",\"last_run_ms\":"; json += String(test.lastRunMs);
    json += ",\"duration_ms\":"; json += String(test.durationMs);
    json += "}";
  }
  json += "]}";
  return json;
}

void handleDiagnosticsStatus() {
  uint32_t started = micros();
  sendHttpResponse(200, "application/json", makeDiagnosticsJson());
  recordHttp("GET", "/api/diagnostics", started, 200);
}

void handleDiagnosticsRun() {
  uint32_t started = micros();
  String testId = server.arg("test");
  bool accepted = startDiagnosticTest(testId.c_str());
  sendHttpResponse(accepted ? 202 : 409, "application/json", makeDiagnosticsJson());
  recordHttp("POST", "/api/diagnostics/run", started, accepted ? 202 : 409);
}

void completeLedDiagnostic(bool passed) {
  DiagnosticTestResult &test = diagnosticTests[DIAG_TEST_LED];
  diagnosticLedAwaitingConfirmation = false;
  diagnosticTestActive = -1;  // Release the global diagnostic lock after operator confirmation.
  snprintf(test.state, sizeof(test.state), "COMPLETE");
  snprintf(test.result, sizeof(test.result), "%s", passed ? "PASS" : "FAIL");
  snprintf(test.detail, sizeof(test.detail), "%s",
           passed ? "Operator confirmed visible red, green, and blue LED output" :
                    "Operator reported one or more RGB LED outputs were not correct");
  addEvent(passed ? "INFO" : "ERROR", passed ?
           "LED RGB visual diagnostic confirmed by operator" :
           "LED RGB visual diagnostic failed by operator confirmation");
  printDiagnosticTestResult(DIAG_TEST_LED);
}

void handleDiagnosticsConfirm() {
  uint32_t started = micros();
  String verdict = server.arg("result");
  bool valid = diagnosticLedAwaitingConfirmation &&
               (verdict == "pass" || verdict == "fail");
  if (valid) {
    completeLedDiagnostic(verdict == "pass");
  }
  sendHttpResponse(valid ? 200 : 409, "application/json", makeDiagnosticsJson());
  recordHttp("POST", "/api/diagnostics/confirm", started, valid ? 200 : 409);
}

// -----------------------------------------------------------------------------
// HTTP server and instrumentation
// -----------------------------------------------------------------------------

void configureWebServer() {
  server.on("/", HTTP_GET, handleRoot);
  server.on("/api/status", HTTP_GET, handleStatus);
  server.on("/api/can-frames", HTTP_GET, handleCANFrames);
  server.on("/api/tx", HTTP_GET, handleCANTxStatus);
  server.on("/api/tx/start", HTTP_POST, handleCANTxStart);
  server.on("/api/tx/stop", HTTP_POST, handleCANTxStop);
  server.on("/api/obd", HTTP_GET, handleOBDStatus);
  server.on("/api/obd/start", HTTP_POST, handleOBDStart);
  server.on("/api/obd/stop", HTTP_POST, handleOBDStop);
  server.on("/api/obd/codes", HTTP_POST, handleOBDCodes);
  server.on("/api/logging", HTTP_GET, handleCANLoggingStatus);
  server.on("/api/logging/start", HTTP_POST, handleCANLoggingStart);
  server.on("/api/logging/stop", HTTP_POST, handleCANLoggingStop);
  server.on("/api/logging/config", HTTP_POST, handleCANLoggingConfig);
  server.on("/api/events", HTTP_GET, handleEvents);
  server.on("/api/http-errors", HTTP_GET, handleHttpErrors);
  server.on("/api/loop-events", HTTP_GET, handleLoopEvents);
  server.on("/api/diagnostics", HTTP_GET, handleDiagnosticsStatus);
  server.on("/api/diagnostics/status", HTTP_GET, handleDiagnosticsStatus);
  server.on("/api/diagnostics/run", HTTP_POST, handleDiagnosticsRun);
  server.on("/api/diagnostics/confirm", HTTP_POST, handleDiagnosticsConfirm);
  server.on("/api/diag-capture", HTTP_POST, handleDiagnosticCaptureRequest);
  server.on("/api/diag-capture/status", HTTP_GET, handleDiagnosticCaptureStatus);
  server.on("/api/verbose", HTTP_GET, handleVerboseStatus);
  server.on("/api/verbose/start", HTTP_POST, handleVerboseStart);
  server.on("/api/verbose/stop", HTTP_POST, handleVerboseStop);
  server.on("/api/verbose/clear", HTTP_POST, handleVerboseClear);
  server.on("/api/verbose/freeze", HTTP_POST, handleVerboseFreeze);
  server.on("/api/verbose/resume", HTTP_POST, handleVerboseResume);
  server.on("/download-verbose", HTTP_GET, handleVerboseDownload);
  server.on("/api/faults", HTTP_GET, handleFaults);
  server.on("/api/files", HTTP_GET, handleFileList);
  server.on("/api/file/delete", HTTP_POST, handleFileDelete);
  server.on("/api/file", HTTP_GET, handleFileView);
  server.on("/download", HTTP_GET, handleFileDownload);
  server.on("/api/reset", HTTP_POST, handleResetRequest);
  server.on("/api/test", HTTP_GET, handleSDTest);
  server.on("/api/client-error", HTTP_POST, handleClientError);
  server.onNotFound(handleNotFound);
}

void sendHttpResponse(int statusCode, const char *contentType, const String &body) {
  server.sendHeader("Cache-Control", "no-store, no-cache, must-revalidate");
  server.sendHeader("Connection", "close");
  server.send(statusCode, contentType, body);
}

void recordHttp(const char *method, const char *route, uint32_t startUs, uint16_t statusCode) {
  uint32_t duration = micros() - startUs;

  httpRequests++;
  httpLastDurationUs = duration;
  snprintf(httpLastRoute, sizeof(httpLastRoute), "%s", route);
  httpLastStatusCode = statusCode;
  if (duration > httpMaxDurationUs) {
    httpMaxDurationUs = duration;
    snprintf(httpMaxRoute, sizeof(httpMaxRoute), "%s", route);
    httpMaxStatusCode = statusCode;
  }

  recordDiagnostic(DIAG_ID_HTTP_HANDLER_US, DIAG_TYPE_U32, duration, statusCode);
  recordDiagnostic(DIAG_ID_HTTP_ROUTE_HASH, DIAG_TYPE_EVENT,
                   diagnosticStringHash(route),
                   !strcmp(method, "POST") ? 2 : 1);
  if (statusCode >= 400) {
    httpErrorResponses++;
    addHttpError(method, route, statusCode);
  }
}

void handleRoot() {
  uint32_t startUs = micros();
  const uint16_t statusCode = 200;
  httpRootRequests++;

  uint32_t buildStartUs = micros();
  uint32_t bodyBytes = (uint32_t)dashboardHtmlLength();
  uint32_t buildUs = micros() - buildStartUs;

  uint32_t sendStartUs = micros();
  server.setContentLength(bodyBytes);
  server.beginRootResponseTrace();
  sendHttpResponse(statusCode, "text/html", "");
  sendDashboardHtml();
  server.endRootResponseTrace();
  uint32_t sendUs = micros() - sendStartUs;

  httpRootLastHeaderRequestedBytes = server.rootHeaderRequestedBytes();
  httpRootLastHeaderAcceptedBytes = server.rootHeaderAcceptedBytes();
  httpRootLastHeaderWriteUs = server.rootHeaderWriteDurationUs();
  if (httpRootLastHeaderWriteUs > httpRootMaxHeaderWriteUs)
    httpRootMaxHeaderWriteUs = httpRootLastHeaderWriteUs;
  httpRootLastBodyRequestedBytes = server.rootBodyRequestedBytes();
  httpRootLastBodyAcceptedBytes = server.rootBodyAcceptedBytes();
  httpRootLastBodyWriteUs = server.rootBodyWriteDurationUs();
  if (httpRootLastBodyWriteUs > httpRootMaxBodyWriteUs)
    httpRootMaxBodyWriteUs = httpRootLastBodyWriteUs;
  httpRootLastWriteCalls = server.rootWriteCallCount();

  httpRootLastBuildUs = buildUs;
  if (buildUs > httpRootMaxBuildUs) {
    httpRootMaxBuildUs = buildUs;
  }
  httpRootLastSendUs = sendUs;
  if (sendUs > httpRootMaxSendUs) {
    httpRootMaxSendUs = sendUs;
  }
  httpRootLastBodyBytes = bodyBytes;
  if (bodyBytes > httpRootMaxBodyBytes) {
    httpRootMaxBodyBytes = bodyBytes;
  }
  httpRootLastStatusCode = statusCode;

  // Record stage timings after sending the response so recorder writes do not
  // contaminate the measured HTML construction or response-send intervals.
  const uint32_t rootRouteHash = diagnosticStringHash("/");
  const uint8_t statusFlag = statusCode <= 255 ? (uint8_t)statusCode : 0;
  recordDiagnostic(DIAG_ID_ROOT_HTML_BUILD_US, DIAG_TYPE_U32, buildUs, rootRouteHash, statusFlag);
  recordDiagnostic(DIAG_ID_ROOT_RESPONSE_SEND_US, DIAG_TYPE_U32, sendUs, rootRouteHash, statusFlag);
  recordDiagnostic(DIAG_ID_ROOT_BODY_BYTES, DIAG_TYPE_U32, bodyBytes, rootRouteHash, statusFlag);
  recordDiagnostic(DIAG_ID_ROOT_HEADER_WRITE_US, DIAG_TYPE_U32, httpRootLastHeaderWriteUs, rootRouteHash, statusFlag);
  recordDiagnostic(DIAG_ID_ROOT_HEADER_BYTES_REQUESTED, DIAG_TYPE_U32, httpRootLastHeaderRequestedBytes, rootRouteHash, statusFlag);
  recordDiagnostic(DIAG_ID_ROOT_HEADER_BYTES_ACCEPTED, DIAG_TYPE_U32, httpRootLastHeaderAcceptedBytes, rootRouteHash, statusFlag);
  recordDiagnostic(DIAG_ID_ROOT_BODY_WRITE_US, DIAG_TYPE_U32, httpRootLastBodyWriteUs, rootRouteHash, statusFlag);
  recordDiagnostic(DIAG_ID_ROOT_BODY_BYTES_REQUESTED, DIAG_TYPE_U32, httpRootLastBodyRequestedBytes, rootRouteHash, statusFlag);
  recordDiagnostic(DIAG_ID_ROOT_BODY_BYTES_ACCEPTED, DIAG_TYPE_U32, httpRootLastBodyAcceptedBytes, rootRouteHash, statusFlag);
  recordDiagnostic(DIAG_ID_ROOT_WRITE_CALLS, DIAG_TYPE_U32, httpRootLastWriteCalls, rootRouteHash, statusFlag);

  recordHttp("GET", "/", startUs, statusCode);
}

void handleStatus() {
  uint32_t startUs = micros();
  httpStatusRequests++;
  StatusJsonTimings timings = {};

  // SD metadata is cached at mount and after completed SD mutations. Do not
  // interrogate the card/filesystem as part of a routine status refresh.
  uint32_t phaseStartUs = micros();
  String json = makeStatusJson(&timings);
  // Includes String construction and all status JSON field generation.
  uint32_t jsonBuildElapsedUs = micros() - phaseStartUs;
  timings.jsonTotalUs = jsonBuildElapsedUs;

  phaseStartUs = micros();
  sendHttpResponse(200, "application/json", json);
  timings.responseSendUs = micros() - phaseStartUs;

  // Record the breakdown after sending the response so recorder writes do not
  // contaminate the measured JSON construction or response-send intervals.
  recordDiagnostic(DIAG_ID_STATUS_SD_REFRESH_US, DIAG_TYPE_U32, timings.sdRefreshUs);
  recordDiagnostic(DIAG_ID_STATUS_SD_CARD_TYPE_US, DIAG_TYPE_U32, timings.sdCardTypeUs);
  recordDiagnostic(DIAG_ID_STATUS_SD_CARD_SIZE_US, DIAG_TYPE_U32, timings.sdCardSizeUs);
  recordDiagnostic(DIAG_ID_STATUS_SD_TOTAL_BYTES_US, DIAG_TYPE_U32, timings.sdTotalBytesUs);
  recordDiagnostic(DIAG_ID_STATUS_SD_USED_BYTES_US, DIAG_TYPE_U32, timings.sdUsedBytesUs);
  recordDiagnostic(DIAG_ID_STATUS_SYSTEM_MEMORY_US, DIAG_TYPE_U32, timings.systemMemoryUs);
  recordDiagnostic(DIAG_ID_STATUS_WIFI_US, DIAG_TYPE_U32, timings.wifiUs);
  recordDiagnostic(DIAG_ID_STATUS_SD_JSON_US, DIAG_TYPE_U32, timings.sdJsonUs);
  recordDiagnostic(DIAG_ID_STATUS_HTTP_LOOP_FAULT_US, DIAG_TYPE_U32, timings.httpLoopFaultUs);
  recordDiagnostic(DIAG_ID_STATUS_CAN_SNAPSHOT_US, DIAG_TYPE_U32, timings.canSnapshotUs);
  recordDiagnostic(DIAG_ID_STATUS_CAN_JSON_US, DIAG_TYPE_U32, timings.canJsonUs);
  recordDiagnostic(DIAG_ID_STATUS_JSON_TOTAL_US, DIAG_TYPE_U32, timings.jsonTotalUs);
  recordDiagnostic(DIAG_ID_STATUS_RESPONSE_SEND_US, DIAG_TYPE_U32, timings.responseSendUs);
  recordDiagnostic(DIAG_ID_STATUS_SYS_HEAP_US, DIAG_TYPE_U32, timings.systemHeapUs);
  recordDiagnostic(DIAG_ID_STATUS_SYS_DEVICE_US, DIAG_TYPE_U32, timings.systemDeviceUs);
  recordDiagnostic(DIAG_ID_STATUS_SYS_RUNTIME_US, DIAG_TYPE_U32, timings.systemRuntimeUs);
  recordDiagnostic(DIAG_ID_STATUS_SYS_HEALTH_US, DIAG_TYPE_U32, timings.systemHealthUs);
  recordDiagnostic(DIAG_ID_STATUS_SYS_HEALTH_DETAILS_US, DIAG_TYPE_U32, timings.systemHealthDetailsUs);
  recordDiagnostic(DIAG_ID_STATUS_SYS_OTHER_US, DIAG_TYPE_U32, timings.systemOtherUs);
  recordDiagnostic(DIAG_ID_STATUS_SYS_CHIP_MODEL_US, DIAG_TYPE_U32, timings.systemChipModelUs);
  recordDiagnostic(DIAG_ID_STATUS_SYS_CHIP_REVISION_US, DIAG_TYPE_U32, timings.systemChipRevisionUs);
  recordDiagnostic(DIAG_ID_STATUS_SYS_CPU_FREQ_US, DIAG_TYPE_U32, timings.systemCpuFreqUs);
  recordDiagnostic(DIAG_ID_STATUS_SYS_FLASH_SIZE_US, DIAG_TYPE_U32, timings.systemFlashSizeUs);
  recordDiagnostic(DIAG_ID_STATUS_SYS_SKETCH_SIZE_US, DIAG_TYPE_U32, timings.systemSketchSizeUs);
  recordDiagnostic(DIAG_ID_STATUS_SYS_FREE_SKETCH_US, DIAG_TYPE_U32, timings.systemFreeSketchUs);

  recordHttp("GET", "/api/status", startUs, 200);
}

void handleCANFrames() {
  uint32_t startUs = micros();
  String json = makeCANFramesJson();
  sendHttpResponse(200, "application/json", json);
  recordHttp("GET", "/api/can-frames", startUs, 200);
}

void handleCANLoggingStatus() {
  uint32_t started = micros();
  sendHttpResponse(200, "application/json", makeCANLoggingJson());
  recordHttp("GET", "/api/logging", started, 200);
}

void handleCANLoggingStart() {
  uint32_t started = micros();
  bool ok = startCANLogging();
  sendHttpResponse(ok ? 200 : 409, "application/json", makeCANLoggingJson());
  recordHttp("POST", "/api/logging/start", started, ok ? 200 : 409);
}

void handleCANLoggingStop() {
  uint32_t started = micros();
  bool ok = stopCANLogging(false);
  sendHttpResponse(ok ? 200 : 409, "application/json", makeCANLoggingJson());
  recordHttp("POST", "/api/logging/stop", started, ok ? 200 : 409);
}

void handleCANLoggingConfig() {
  uint32_t started = micros();
  uint32_t mib = (uint32_t)server.arg("fileSizeMiB").toInt();
  bool ok = setCANLogFileSizeMiB(mib, true);
  String response = makeCANLoggingJson();
  if (!ok) {
    response = "{\"error\":\"File size must be 1-64 MiB; configuration can only change while capture is stopped.\"}";
  }
  sendHttpResponse(ok ? 200 : 409, "application/json", response);
  recordHttp("POST", "/api/logging/config", started, ok ? 200 : 409);
}

void handleEvents() {
  uint32_t startUs = micros();
  httpEventsRequests++;

  String json = makeEventsJson();
  sendHttpResponse(200, "application/json", json);
  recordHttp("GET", "/api/events", startUs, 200);
}

void handleSDTest() {
  uint32_t startUs = micros();
  httpTestRequests++;

  bool result = runSDTest();
  String json = makeStatusJson();
  uint16_t code = result ? 200 : 500;

  sendHttpResponse(code, "application/json", json);
  recordHttp("GET", "/api/test", startUs, code);
}

void handleClientError() {
  uint32_t startUs = micros();
  httpClientErrorReports++;

  String report = server.arg("plain");
  report.replace("\r", " ");
  report.replace("\n", " ");
  if (report.length() > 60) report.remove(60);

  char message[80];
  snprintf(message, sizeof(message), "Browser fetch failure: %s", report.c_str());
  addEvent("WARN", message);

  sendHttpResponse(204, "text/plain", "");
  recordHttp("POST", "/api/client-error", startUs, 204);
}

void handleNotFound() {
  uint32_t startUs = micros();
  httpNotFoundRequests++;

  String route = server.uri();
  String method = server.method() == HTTP_POST ? "POST" :
                  server.method() == HTTP_PUT ? "PUT" :
                  server.method() == HTTP_DELETE ? "DELETE" :
                  server.method() == HTTP_HEAD ? "HEAD" : "GET/OTHER";
  String response = "Not found: " + route;
  sendHttpResponse(404, "text/plain", response);
  recordHttp(method.c_str(), route.c_str(), startUs, 404);
}

void handleHttpErrors() {
  uint32_t startUs = micros();
  String json = makeHttpErrorsJson();
  sendHttpResponse(200, "application/json", json);
  recordHttp("GET", "/api/http-errors", startUs, 200);
}

void handleLoopEvents() {
  uint32_t startUs = micros();
  String json = makeLoopEventsJson();
  sendHttpResponse(200, "application/json", json);
  recordHttp("GET", "/api/loop-events", startUs, 200);
}

void handleVerboseStatus() {
  uint32_t started = micros();
  sendHttpResponse(200, "application/json", makeVerboseStatusJson());
  recordHttp("GET", "/api/verbose", started, 200);
}

void handleVerboseStart() {
  uint32_t started = micros();
  setVerboseLogging(true);
  sendHttpResponse(200, "application/json", makeVerboseStatusJson());
  recordHttp("POST", "/api/verbose/start", started, 200);
}

void handleVerboseStop() {
  uint32_t started = micros();
  setVerboseLogging(false);
  sendHttpResponse(200, "application/json", makeVerboseStatusJson());
  recordHttp("POST", "/api/verbose/stop", started, 200);
}

void handleVerboseClear() {
  uint32_t started = micros();
  clearVerboseRecords();
  sendHttpResponse(200, "application/json", makeVerboseStatusJson());
  recordHttp("POST", "/api/verbose/clear", started, 200);
}

void handleVerboseFreeze() {
  uint32_t started = micros();
  addEvent("INFO", "Verbose diagnostic buffer frozen");
  verboseLoggingFrozen = true;
  sendHttpResponse(200, "application/json", makeVerboseStatusJson());
  recordHttp("POST", "/api/verbose/freeze", started, 200);
}

void handleVerboseResume() {
  uint32_t started = micros();
  setVerboseLogging(true);
  sendHttpResponse(200, "application/json", makeVerboseStatusJson());
  recordHttp("POST", "/api/verbose/resume", started, 200);
}

void handleVerboseDownload() {
  uint32_t started = micros();
  if (canLoggingActive || canLoggingStopping || canLogRotating) {
    sendHttpResponse(409, "application/json",
                     "{\"error\":\"Stop CAN capture before downloading verbose diagnostics.\"}");
    recordHttp("GET", "/download-verbose", started, 409);
    return;
  }
  uint16_t snapshotHead;
  uint16_t snapshotCount;
  portENTER_CRITICAL(&diagnosticMux);
  snapshotHead = diagnosticRecordHead;
  snapshotCount = diagnosticRecordCount;
  portEXIT_CRITICAL(&diagnosticMux);

  webTransferActive = true;
  webTransferStartedMs = millis();
  webTransferStartedUs = micros();
  snprintf(webTransferName, sizeof(webTransferName), "verbose diagnostics");
  webTransferCount++;
  server.sendHeader("Content-Disposition", "attachment; filename=DIAG_VERBOSE.csv");
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "text/csv", "");
  char metadata[128];
  snprintf(metadata, sizeof(metadata),
           "# diagnostic_format_version=%u,record_size=%u,boot_id=%lu,timestamp=esp_timer_get_time_us_since_boot\r\n",
           (unsigned)DIAG_RECORD_FORMAT_VERSION, (unsigned)sizeof(DiagnosticRecord),
           (unsigned long)faultBootId);
  server.sendContent(metadata);
  serviceCooperativeTransfer();
  server.sendContent("timestamp_us,record_id,name,type,value,context,flags,detail\r\n");
  serviceCooperativeTransfer();

  String chunk;
  chunk.reserve(768);
  bool transferComplete = true;
  uint16_t first = (snapshotHead + DIAG_RECORD_CAPACITY - snapshotCount) % DIAG_RECORD_CAPACITY;
  for (uint16_t i = 0; i < snapshotCount; i++) {
    if (!server.client().connected()) { transferComplete = false; break; }
    DiagnosticRecord record;
    portENTER_CRITICAL(&diagnosticMux);
    record = diagnosticRecords[(first + i) % DIAG_RECORD_CAPACITY];
    portEXIT_CRITICAL(&diagnosticMux);

    chunk += String((unsigned long long)record.timestampUs);
    chunk += ","; chunk += String(record.recordId);
    chunk += ","; chunk += diagnosticRecordName(record.recordId);
    chunk += ","; chunk += diagnosticRecordTypeName(record.dataType);
    chunk += ",";
    if (record.dataType == DIAG_TYPE_I32) chunk += String((long)(int32_t)record.value);
    else chunk += String((unsigned long)record.value);
    chunk += ","; chunk += String((unsigned long)record.context);
    chunk += ","; chunk += String(record.flags);
    chunk += ",\""; chunk += diagnosticRecordDetail(record); chunk += "\"";
    chunk += "\r\n";
    if (chunk.length() >= 640) {
      server.sendContent(chunk);
      chunk = "";
      serviceCooperativeTransfer();
    }
  }
  if (chunk.length()) {
    server.sendContent(chunk);
    serviceCooperativeTransfer();
  }
  server.sendContent("");
  if (!transferComplete) webTransferFailures++;
  webTransferLastDurationMs = millis() - webTransferStartedMs;
  webTransferDurationCurrentLoopUs += micros() - webTransferStartedUs;
  webTransferActive = false;
  snprintf(webTransferName, sizeof(webTransferName), "none");
  recordHttp("GET", "/download-verbose", started, transferComplete ? 200 : 500);
}

// -----------------------------------------------------------------------------
// System status, health, JSON helpers
// -----------------------------------------------------------------------------

String formatUptime(uint32_t milliseconds) {
  uint32_t seconds = milliseconds / 1000;
  uint32_t days = seconds / 86400;
  seconds %= 86400;
  uint32_t hours = seconds / 3600;
  seconds %= 3600;
  uint32_t minutes = seconds / 60;
  seconds %= 60;

  char buffer[40];
  snprintf(buffer, sizeof(buffer), "%lu d %02lu:%02lu:%02lu",
           (unsigned long)days, (unsigned long)hours,
           (unsigned long)minutes, (unsigned long)seconds);
  return String(buffer);
}

String getResetReasonText() {
  switch (esp_reset_reason()) {
    case ESP_RST_UNKNOWN:   return "Unknown";
    case ESP_RST_POWERON:   return "Power-on";
    case ESP_RST_EXT:       return "External reset";
    case ESP_RST_SW:        return "Software reset";
    case ESP_RST_PANIC:     return "Exception/panic";
    case ESP_RST_INT_WDT:   return "Interrupt watchdog";
    case ESP_RST_TASK_WDT:  return "Task watchdog";
    case ESP_RST_WDT:       return "Other watchdog";
    case ESP_RST_DEEPSLEEP: return "Deep-sleep wake";
    case ESP_RST_BROWNOUT:  return "Brownout";
    case ESP_RST_SDIO:      return "SDIO reset";
    default:                return "Other";
  }
}

String getArduinoCoreVersion() {
#ifdef ESP_ARDUINO_VERSION_STR
  return String(ESP_ARDUINO_VERSION_STR);
#elif defined(ESP_ARDUINO_VERSION_MAJOR)
  return String(ESP_ARDUINO_VERSION_MAJOR) + "." +
         String(ESP_ARDUINO_VERSION_MINOR) + "." +
         String(ESP_ARDUINO_VERSION_PATCH);
#else
  return "Not exposed by core";
#endif
}

void initializeSystemInfoCache() {
  // These values are fixed for this boot. ESP.getSketchSize() is deliberately
  // called here, not from makeStatusJson(), because it is unusually expensive
  // on the installed Arduino-ESP32 core.
  systemInfo.arduinoCoreVersion = getArduinoCoreVersion();
  systemInfo.espIdfVersion = ESP.getSdkVersion();
  systemInfo.chipModel = ESP.getChipModel();
  systemInfo.chipRevision = ESP.getChipRevision();
  systemInfo.cpuMHz = ESP.getCpuFreqMHz();
  systemInfo.flashChipSize = ESP.getFlashChipSize();
  systemInfo.sketchSize = ESP.getSketchSize();
  systemInfo.freeSketchSpace = ESP.getFreeSketchSpace();
  systemInfo.resetReason = getResetReasonText();
  systemInfo.initialized = true;
}

void initializeSystemNetworkIdentityCache() {
  // The AP must be started before its MAC address can be queried.
  systemInfo.apMac = WiFi.softAPmacAddress();
  systemInfo.staMac = WiFi.macAddress();
}

String jsonEscape(const String &value) {
  String escaped;
  escaped.reserve(value.length() + 8);

  for (size_t i = 0; i < value.length(); i++) {
    char c = value[i];
    if (c == '"' || c == '\\') {
      escaped += '\\';
      escaped += c;
    } else if (c == '\n') {
      escaped += "\\n";
    } else if (c == '\r') {
      escaped += "\\r";
    } else if ((uint8_t)c >= 0x20) {
      escaped += c;
    }
  }
  return escaped;
}

String getSystemHealth() {
  if (!wifiApStarted || !sdReady || !sdTestPassed) return "FAIL";
  if (!preferencesReady || !diagnosticPreferencesReady || !faultBootIdPersistent ||
      !mdnsStarted || sdWriteFailures || sdReadFailures || sdMountFailures ||
      httpErrorResponses || httpClientErrorReports || getActiveFaultCount() ||
      faultQueueDropCount || faultLogWriteFailures || canRxQueueFullCount ||
      canDriverRxMissedCount || canDriverRxOverrunCount ||
      (canDriverInstalled && !canRxTaskStarted) ||
      (configuredStaSsid.length() > 0 && !wifiStaConnected &&
       !wifiStaConnecting && !wifiStaManuallyDisconnected)) return "WARN";
  return "PASS";
}

String getSystemHealthDetails() {
  String details;
  details.reserve(420);
  if (!wifiApStarted) details += "Wi-Fi access point failed to start; ";
  if (!sdReady) details += "SD card is not mounted; ";
  if (!sdTestPassed) details += "Latest SD verification has not passed; ";
  if (!preferencesReady) details += "Network Preferences unavailable; ";
  if (!diagnosticPreferencesReady || !faultBootIdPersistent) details += "Persistent diagnostic boot ID unavailable; ";
  if (!mdnsStarted) details += "mDNS responder is not running; ";
  if (sdMountFailures) details += "SD mount failures=" + String(sdMountFailures) + "; ";
  if (sdWriteFailures) details += "SD write failures=" + String(sdWriteFailures) + "; ";
  if (sdReadFailures) details += "SD read failures=" + String(sdReadFailures) + "; ";
  if (httpErrorResponses) details += "HTTP 4xx/5xx responses=" + String(httpErrorResponses) + "; ";
  if (httpClientErrorReports) details += "Browser-reported fetch errors=" + String(httpClientErrorReports) + "; ";
  if (configuredStaSsid.length() > 0 && !wifiStaConnected && !wifiStaConnecting &&
      !wifiStaManuallyDisconnected) details += "Configured infrastructure Wi-Fi is disconnected; ";
  for (uint8_t i = 0; i < FAULT_ID_COUNT; i++) {
    if (activeFaults[i].active) {
      details += String(activeFaults[i].subsystem) + " fault: " +
                 String(activeFaults[i].description) + "; ";
    }
  }
  if (faultQueueDropCount) details += "Fault-event queue drops=" + String(faultQueueDropCount) + "; ";
  if (faultLogWriteFailures) details += "Fault-file write failures=" + String(faultLogWriteFailures) + "; ";
  if (canLogQueueDrops) details += "CAN capture queue/write drops=" + String(canLogQueueDrops) + "; ";
  if (canLogWriteFailures) details += "CAN capture write failures=" + String(canLogWriteFailures) + "; ";
  if (canRxQueueFullCount) details += "TWAI RX queue-full alerts=" + String(canRxQueueFullCount) + "; ";
  if (canDriverRxMissedCount) details += "TWAI driver missed frames=" + String(canDriverRxMissedCount) + "; ";
  if (canDriverRxOverrunCount) details += "TWAI driver RX overruns=" + String(canDriverRxOverrunCount) + "; ";
  if (canDriverInstalled && !canRxTaskStarted) details += "CAN receive task is not running; ";
  if (details.length() == 0) return "No active health warnings.";
  details.remove(details.length() - 2);
  return details;
}

void printSystemHealthDetails() {
  Serial.print(F("Health detail:        "));
  Serial.println(getSystemHealthDetails());
}

String makeStatusJson(StatusJsonTimings *timings) {
  uint32_t functionStartUs = micros();
  uint32_t phaseStartUs = functionStartUs;
  uint32_t systemOperationStartUs = timings ? micros() : 0;
  uint32_t freeHeap = ESP.getFreeHeap();
  uint32_t largestBlock = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
  uint32_t internalFree = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (timings) timings->systemHeapUs += micros() - systemOperationStartUs;
  float fragmentation = freeHeap ? 100.0f * (1.0f - ((float)largestBlock / (float)freeHeap)) : 0.0f;

  uint32_t canFramesReceivedSnapshot, canStandardFramesSnapshot, canExtendedFramesSnapshot;
  uint32_t canRemoteFramesSnapshot, canHistoryOverwritesSnapshot, canRxQueueFullSnapshot;
  uint32_t canReceiveErrorsSnapshot, canQueueDepthSnapshot, canQueueMaxDepthSnapshot;
  uint32_t canRxMissedSnapshot, canRxOverrunSnapshot, canRxErrorSnapshot, canTxErrorSnapshot;
  uint32_t canBusErrorsSnapshot, canArbLostSnapshot, canTxFailedSnapshot;
  uint32_t canHistoryCountSnapshot, canLastErrorSnapshot;
  uint64_t canLastFrameTimestampSnapshot;
  bool canRxTaskRunningSnapshot;
  uint32_t canSnapshotStartUs = micros();
  portENTER_CRITICAL(&canMux);
  canFramesReceivedSnapshot = canFramesReceived;
  canStandardFramesSnapshot = canStandardFrames;
  canExtendedFramesSnapshot = canExtendedFrames;
  canRemoteFramesSnapshot = canRemoteFrames;
  canHistoryOverwritesSnapshot = canHistoryOverwrites;
  canRxQueueFullSnapshot = canRxQueueFullCount;
  canReceiveErrorsSnapshot = canReceiveErrors;
  canQueueDepthSnapshot = canDriverRxQueueDepth;
  canQueueMaxDepthSnapshot = canDriverRxQueueMaxDepth;
  canRxMissedSnapshot = canDriverRxMissedCount;
  canRxOverrunSnapshot = canDriverRxOverrunCount;
  canRxErrorSnapshot = canDriverRxErrorCounter;
  canTxErrorSnapshot = canDriverTxErrorCounter;
  canBusErrorsSnapshot = canDriverBusErrorCount;
  canArbLostSnapshot = canDriverArbitrationLostCount;
  canTxFailedSnapshot = canDriverTxFailedCount;
  canLastFrameTimestampSnapshot = canLastFrameTimestampUs;
  canHistoryCountSnapshot = canFrameHistoryCount;
  canLastErrorSnapshot = canLastError;
  canRxTaskRunningSnapshot = canRxTaskRunning;
  portEXIT_CRITICAL(&canMux);
  if (timings) timings->canSnapshotUs = micros() - canSnapshotStartUs;

  String json;
  json.reserve(4400);

  json += "{";
  json += "\"project\":\"" + String(PROJECT_NAME) + "\",";
  json += "\"firmware\":\"" + String(FIRMWARE_VERSION) + "\",";
  json += "\"build\":\"" + String(BUILD_LABEL) + "\",";

  {
    if (timings) systemOperationStartUs = micros();
    json += "\"arduinoCore\":\"" + jsonEscape(systemInfo.arduinoCoreVersion) + "\",";
  }

  {
    if (timings) systemOperationStartUs = micros();
    json += "\"espIdf\":\"" + jsonEscape(systemInfo.espIdfVersion) + "\",";
  }

  json += "\"chip\":\"" + jsonEscape(systemInfo.chipModel) + "\",";
  json += "\"chipRevision\":" + String(systemInfo.chipRevision) + ",";
  json += "\"cpuMHz\":" + String(systemInfo.cpuMHz) + ",";
  json += "\"flashMB\":" + String((double)systemInfo.flashChipSize / 1048576.0, 1) + ",";
  json += "\"sketchKB\":" + String((double)systemInfo.sketchSize / 1024.0, 1) + ",";
  json += "\"freeSketchKB\":" + String((double)systemInfo.freeSketchSpace / 1024.0, 1) + ",";

  json += "\"uptimeMs\":" + String(millis() - bootMillis) + ",";
  {
    if (timings) systemOperationStartUs = micros();
    String uptimeText = formatUptime(millis() - bootMillis);
    if (timings) timings->systemRuntimeUs += micros() - systemOperationStartUs;
    json += "\"uptime\":\"" + uptimeText + "\",";
  }

  {
    if (timings) systemOperationStartUs = micros();
    json += "\"resetReason\":\"" + systemInfo.resetReason + "\",";
  }

  {
    if (timings) systemOperationStartUs = micros();
    String systemHealth = getSystemHealth();
    if (timings) timings->systemHealthUs += micros() - systemOperationStartUs;
    json += "\"health\":\"" + systemHealth + "\",";
  }

  {
    if (timings) systemOperationStartUs = micros();
    String systemHealthDetails = getSystemHealthDetails();
    if (timings) timings->systemHealthDetailsUs += micros() - systemOperationStartUs;
    json += "\"healthDetails\":\"" + jsonEscape(systemHealthDetails) + "\",";
  }

  json += "\"heapFree\":" + String(freeHeap) + ",";
  if (timings) systemOperationStartUs = micros();
  uint32_t minimumFreeHeap = ESP.getMinFreeHeap();
  if (timings) timings->systemHeapUs += micros() - systemOperationStartUs;
  json += "\"heapMinimum\":" + String(minimumFreeHeap) + ",";
  json += "\"heapLargestBlock\":" + String(largestBlock) + ",";
  json += "\"heapInternalFree\":" + String(internalFree) + ",";
  json += "\"heapFragmentationPercent\":" + String(fragmentation, 1) + ",";
  if (timings) {
    timings->systemMemoryUs = (micros() - phaseStartUs) - timings->canSnapshotUs;
    uint32_t measuredSystemOperationsUs = timings->systemHeapUs +
                                          timings->systemDeviceUs +
                                          timings->systemRuntimeUs +
                                          timings->systemHealthUs +
                                          timings->systemHealthDetailsUs;
    timings->systemOtherUs = timings->systemMemoryUs > measuredSystemOperationsUs
                               ? timings->systemMemoryUs - measuredSystemOperationsUs
                               : 0;
  }
  phaseStartUs = micros();

  json += "\"wifiMode\":\"AP+STA\",";
  json += "\"apStarted\":";
  json += (wifiApStarted ? "true" : "false");
  json += ",\"apSsid\":\"" + String(WIFI_AP_SSID) + "\",";
  json += "\"apIp\":\"" + WiFi.softAPIP().toString() + "\",";
  json += "\"apMac\":\"" + systemInfo.apMac + "\",";
  json += "\"apClients\":" + String(WiFi.softAPgetStationNum()) + ",";
  json += "\"staConfigured\":";
  json += (configuredStaSsid.length() ? "true" : "false");
  json += ",\"staSsid\":\"" + jsonEscape(configuredStaSsid) + "\",";
  json += "\"staConnected\":";
  json += (wifiStaConnected ? "true" : "false");
  const char *staState = wifiStaConnected ? "CONNECTED" :
                         (wifiStaConnecting ? "CONNECTING" :
                         (wifiStaManuallyDisconnected ? "MANUALLY_DISCONNECTED" :
                         (configuredStaSsid.length() == 0 ? "NOT_CONFIGURED" : "DISCONNECTED")));
  json += ",\"staState\":\"" + String(staState) + "\",";
  json += "\"staConnecting\":" + String(wifiStaConnecting ? "true" : "false");
  json += ",\"staIp\":\"" + (wifiStaConnected ? WiFi.localIP().toString() : String("0.0.0.0")) + "\",";
  json += "\"staRssi\":" + String(wifiStaConnected ? WiFi.RSSI() : 0) + ",";
  json += "\"staMac\":\"" + systemInfo.staMac + "\",";
  json += "\"staAttempts\":" + String(staConnectAttempts) + ",";
  json += "\"staDisconnects\":" + String(staDisconnectCount) + ",";
  json += "\"staLastDisconnectReason\":" + String(lastStaDisconnectReason) + ",";
  json += "\"staLastConnectionDurationMs\":" + String(lastStaConnectionDurationMs) + ",";
  json += "\"mdnsStarted\":";
  json += (mdnsStarted ? "true" : "false");
  json += ",\"mdnsHostname\":\"" + String(MDNS_HOSTNAME) + ".local\",";
  json += "\"mdnsStartAttempts\":" + String(mdnsStartAttempts) + ",";
  json += "\"mdnsStartSuccesses\":" + String(mdnsStartSuccesses) + ",";
  json += "\"mdnsStartFailures\":" + String(mdnsStartFailures) + ",";
  json += "\"mdnsRestarts\":" + String(mdnsRestartCount) + ",";
  json += "\"mdnsManualRestarts\":" + String(mdnsRestartCount) + ",";
  json += "\"mdnsAutoRestartOnWiFiChange\":false,";
  json += "\"mdnsApNetifEnabled\":" + String(MDNS_AP_NETIF_ENABLED ? "true" : "false") + ",";
  json += "\"mdnsStaNetifEnabled\":" + String(MDNS_STA_NETIF_ENABLED ? "true" : "false") + ",";
  json += "\"mdnsLastInterfaceChangeUptimeMs\":" + String(mdnsLastInterfaceChangeMs) + ",";
  json += "\"wifiEventDiagnosticAccepted\":" + String((uint32_t)wifiEventDiagnosticAccepted) + ",";
  json += "\"wifiEventDiagnosticDrops\":" + String((uint32_t)wifiEventDiagnosticDrops) + ",";
  json += "\"wifiEventDiagnosticProcessed\":" + String(wifiEventDiagnosticProcessed) + ",";
  json += "\"wifiEventDiagnosticLastId\":" + String(wifiEventDiagnosticLastId) + ",";
  json += "\"wifiEventDiagnosticLastName\":\"" + jsonEscape(String(wifiEventDiagnosticLastName)) + "\",";
  json += "\"wifiEventDiagnosticLastUptimeMs\":" + String(wifiEventDiagnosticLastUptimeMs) + ",";
  json += "\"mdnsKnownIssue\":true,";
  json += "\"mdnsRuntimeResolutionVerified\":" + String(MDNS_RUNTIME_RESOLUTION_VERIFIED ? "true" : "false") + ",";
  json += "\"mdnsQueryRxInstrumented\":" + String(MDNS_QUERY_RX_INSTRUMENTED ? "true" : "false") + ",";
  json += "\"mdnsResponseTxInstrumented\":" + String(MDNS_RESPONSE_TX_INSTRUMENTED ? "true" : "false") + ",";
  json += "\"mdnsHttpServiceAdded\":" + String(mdnsHttpServiceAdded ? "true" : "false") + ",";
  json += "\"mdnsCurrentInterfaceMask\":" + String((int)((wifiApStarted ? 1 : 0) | (wifiStaConnected ? 2 : 0))) + ",";
  json += "\"mdnsLastStartInterfaceMask\":" + String((int)mdnsLastStartInterfaceMask) + ",";
  json += "\"mdnsLastStartApIp\":\"" + String(mdnsLastStartApIp) + "\",";
  json += "\"mdnsLastStartStaIp\":\"" + String(mdnsLastStartStaIp) + "\",";
  json += "\"mdnsServiceAddFailures\":" + String(mdnsServiceAddFailures) + ",";
  json += "\"mdnsLastServiceAddUptimeMs\":" + String(mdnsLastServiceAddMs) + ",";
  json += "\"mdnsLastAttemptUptimeMs\":" + String(lastMdnsAttemptMs) + ",";
  json += "\"mdnsInterfaceChanges\":" + String(mdnsInterfaceChangeCount) + ",";
  json += "\"mdnsLifecycleEvents\":" + String(mdnsLifecycleEventCount) + ",";
  json += "\"mdnsLastEvent\":\"" + jsonEscape(String(mdnsLastEvent)) + "\",";
  json += "\"mdnsLastEventDetail\":\"" + jsonEscape(String(mdnsLastEventDetail)) + "\",";
  json += "\"mdnsLastEventUptimeMs\":" + String(mdnsLastEventMs) + ",";
  json += "\"mdnsLastResult\":\"" + jsonEscape(String(mdnsLastResult)) + "\",";
  json += "\"mdnsLastRestartReason\":\"" + jsonEscape(String(mdnsLastRestartReason)) + "\",";
  json += "\"webServerStarted\":" + String(webServerStarted ? "true" : "false") + ",";
  json += "\"webTransferActive\":" + String(webTransferActive ? "true" : "false") + ",";
  json += "\"webTransferLastDurationMs\":" + String(webTransferLastDurationMs) + ",";
  json += "\"webTransferCount\":" + String(webTransferCount) + ",";
  json += "\"webTransferFailures\":" + String(webTransferFailures) + ",";
  json += "\"serialDeferredCount\":" + String(serialDeferredCount) + ",";
  if (timings) timings->wifiUs = micros() - phaseStartUs;
  phaseStartUs = micros();

  json += "\"sdReady\":";
  json += (sdReady ? "true" : "false");
  json += ",\"sdCardType\":\"" + sdCardTypeText + "\",";
  json += "\"sdCardMB\":" + String((double)sdCardCapacityBytes / 1048576.0, 1) + ",";
  json += "\"sdTotalMB\":" + String((double)sdTotalBytes / 1048576.0, 1) + ",";
  json += "\"sdUsedMB\":" + String((double)sdUsedBytes / 1048576.0, 1) + ",";
  json += "\"sdFreeMB\":" + String((double)(sdTotalBytes - sdUsedBytes) / 1048576.0, 1) + ",";
  json += "\"sdMountAttempts\":" + String(sdMountAttempts) + ",";
  json += "\"sdMountFailures\":" + String(sdMountFailures) + ",";
  json += "\"sdTestCount\":" + String(sdTestCount) + ",";
  json += "\"sdTestPassed\":";
  json += (sdTestPassed ? "true" : "false");
  json += ",\"sdTestDurationMs\":" + String(sdTestDurationMs) + ",";
  json += "\"sdTestResult\":\"" + jsonEscape(sdLastResult) + "\",";
  json += "\"sdWriteOperations\":" + String(sdWriteOperations) + ",";
  json += "\"sdWriteFailures\":" + String(sdWriteFailures) + ",";
  json += "\"sdReadOperations\":" + String(sdReadOperations) + ",";
  json += "\"sdReadFailures\":" + String(sdReadFailures) + ",";
  json += "\"sdLastWriteMs\":" + String(sdLastWriteDurationMs) + ",";
  json += "\"sdMaxWriteMs\":" + String(sdMaxWriteDurationMs) + ",";
  json += "\"sdAverageWriteMs\":" + String(sdWriteOperations ? (double)sdTotalWriteDurationMs / sdWriteOperations : 0.0, 2) + ",";
  json += "\"sdLastReadMs\":" + String(sdLastReadDurationMs) + ",";
  json += "\"sdMaxReadMs\":" + String(sdMaxReadDurationMs) + ",";
  json += "\"sdAverageReadMs\":" + String(sdReadOperations ? (double)sdTotalReadDurationMs / sdReadOperations : 0.0, 2) + ",";
  if (timings) timings->sdJsonUs = micros() - phaseStartUs;
  phaseStartUs = micros();

  json += "\"httpRequests\":" + String(httpRequests) + ",";
  json += "\"httpRootRequests\":" + String(httpRootRequests) + ",";
  json += "\"httpStatusRequests\":" + String(httpStatusRequests) + ",";
  json += "\"httpTestRequests\":" + String(httpTestRequests) + ",";
  json += "\"httpEventsRequests\":" + String(httpEventsRequests) + ",";
  json += "\"httpClientErrorReports\":" + String(httpClientErrorReports) + ",";
  json += "\"httpNotFoundRequests\":" + String(httpNotFoundRequests) + ",";
  json += "\"httpErrorResponses\":" + String(httpErrorResponses) + ",";
  json += "\"httpLastRoute\":\"" + String(httpLastRoute) + "\",";
  json += "\"httpLastStatusCode\":" + String(httpLastStatusCode) + ",";
  json += "\"httpLastDurationUs\":" + String(httpLastDurationUs) + ",";
  json += "\"httpMaxDurationUs\":" + String(httpMaxDurationUs) + ",";
  json += "\"httpMaxRoute\":\"" + String(httpMaxRoute) + "\",";
  json += "\"httpMaxStatusCode\":" + String(httpMaxStatusCode) + ",";
  json += "\"httpRootLastBuildUs\":" + String(httpRootLastBuildUs) + ",";
  json += "\"httpRootMaxBuildUsSinceBoot\":" + String(httpRootMaxBuildUs) + ",";
  json += "\"httpRootLastSendUs\":" + String(httpRootLastSendUs) + ",";
  json += "\"httpRootMaxSendUsSinceBoot\":" + String(httpRootMaxSendUs) + ",";
  json += "\"httpRootLastBodyBytes\":" + String(httpRootLastBodyBytes) + ",";
  json += "\"httpRootMaxBodyBytesSinceBoot\":" + String(httpRootMaxBodyBytes) + ",";
  json += "\"httpRootLastStatusCode\":" + String(httpRootLastStatusCode) + ",";
  json += "\"httpRootLastHeaderRequestedBytes\":" + String(httpRootLastHeaderRequestedBytes) + ",";
  json += "\"httpRootLastHeaderAcceptedBytes\":" + String(httpRootLastHeaderAcceptedBytes) + ",";
  json += "\"httpRootLastHeaderWriteUs\":" + String(httpRootLastHeaderWriteUs) + ",";
  json += "\"httpRootMaxHeaderWriteUsSinceBoot\":" + String(httpRootMaxHeaderWriteUs) + ",";
  json += "\"httpRootLastBodyRequestedBytes\":" + String(httpRootLastBodyRequestedBytes) + ",";
  json += "\"httpRootLastBodyAcceptedBytes\":" + String(httpRootLastBodyAcceptedBytes) + ",";
  json += "\"httpRootLastBodyWriteUs\":" + String(httpRootLastBodyWriteUs) + ",";
  json += "\"httpRootMaxBodyWriteUsSinceBoot\":" + String(httpRootMaxBodyWriteUs) + ",";
  json += "\"httpRootLastWriteCalls\":" + String(httpRootLastWriteCalls) + ",";
  json += "\"httpErrorHistoryCount\":" + String(httpErrorCount) + ",";

  json += "\"loopCount\":" + String(loopCount) + ",";
  json += "\"loopLastDurationUs\":" + String(loopLastDurationUs) + ",";
  json += "\"loopMaxDurationUs\":" + String(loopMaxDurationUs) + ",";
  json += "\"loopLastGapUs\":" + String(loopLastGapUs) + ",";
  json += "\"loopMaxGapUs\":" + String(loopMaxGapUs) + ",";
  json += "\"loopTimingEventCount\":" + String(loopTimingEventCount) + ",";
  json += "\"loopDiagnosticThresholdMs\":" + String(loopDiagnosticThresholdMs) + ",";
  json += "\"loopEventHistoryCount\":" + String(loopEventCount) + ",";
  json += "\"eventCount\":" + String(eventCount) + ",";
  json += "\"bootCheckpointCount\":" + String(bootCheckpointCount) + ",";
  json += "\"faultActiveCount\":" + String(getActiveFaultCount()) + ",";
  json += "\"faultQueueCount\":" + String(faultQueueCount) + ",";
  json += "\"faultQueueDrops\":" + String(faultQueueDropCount) + ",";
  json += "\"faultLogReady\":" + String(faultLogReady ? "true" : "false") + ",";
  json += "\"faultLogWriteFailures\":" + String(faultLogWriteFailures) + ",";
  json += "\"ledState\":\"" + String(getLedPatternText()) + "\",";
  if (timings) timings->httpLoopFaultUs = micros() - phaseStartUs;
  phaseStartUs = micros();
  json += "\"canInitialized\":" + String(canInitialized ? "true" : "false") + ",";
  json += "\"canTxActive\":" + String(canTxActive ? "true" : "false") + ",";
  json += "\"canTxMode\":\"" + String(canTxModeConfigured ? (canTxConfiguredNoAck ? "NO_ACK_TEST" : "NORMAL") : "LISTEN_ONLY") + "\",";
  json += "\"canTxSelfReception\":" + String(canTxSelfReception ? "true" : "false") + ",";
  json += "\"canTxNoAck\":" + String(canTxNoAck ? "true" : "false") + ",";
  json += "\"canTxSubmitted\":" + String(canTxSubmitted) + ",";
  json += "\"canTxSucceeded\":" + String(canTxSucceeded) + ",";
  json += "\"canTxFailed\":" + String(canTxFailed) + ",";
  json += "\"canState\":\"" + jsonEscape(canStateText) + "\",";
  json += "\"canBitrate\":" + String(canCurrentBitrate) + ",";
  json += "\"canRxPin\":" + String(CAN_RX_PIN) + ",";
  json += "\"canTxPin\":" + String(CAN_TX_PIN) + ",";
  json += "\"canInitAttempts\":" + String(canInitAttempts) + ",";
  json += "\"canInitFailures\":" + String(canInitFailures) + ",";
  json += "\"canBusOffCount\":" + String(canBusOffCount) + ",";
  json += "\"canRecoveryCount\":" + String(canRecoveryCount) + ",";
  json += "\"canRecoveryAttempts\":" + String(canRecoveryAttempts) + ",";
  json += "\"canRxTaskStarted\":" + String(canRxTaskStarted ? "true" : "false") + ",";
  json += "\"canRxTaskRunning\":" + String(canRxTaskRunningSnapshot ? "true" : "false") + ",";
  json += "\"canFramesReceived\":" + String(canFramesReceivedSnapshot) + ",";
  json += "\"canFramesTransmitted\":" + String(canFramesTransmitted) + ",";
  json += "\"canSelfReceivedCount\":" + String(canSelfReceivedCount) + ",";
  json += "\"canStandardFrames\":" + String(canStandardFramesSnapshot) + ",";
  json += "\"canExtendedFrames\":" + String(canExtendedFramesSnapshot) + ",";
  json += "\"canRemoteFrames\":" + String(canRemoteFramesSnapshot) + ",";
  json += "\"canHistoryCount\":" + String(canHistoryCountSnapshot) + ",";
  json += "\"canHistoryOverwrites\":" + String(canHistoryOverwritesSnapshot) + ",";
  json += "\"canRxQueueFullCount\":" + String(canRxQueueFullSnapshot) + ",";
  json += "\"canReceiveErrors\":" + String(canReceiveErrorsSnapshot) + ",";
  json += "\"canDriverRxQueueDepth\":" + String(canQueueDepthSnapshot) + ",";
  json += "\"canDriverRxQueueMaxDepth\":" + String(canQueueMaxDepthSnapshot) + ",";
  json += "\"canDriverRxMissedCount\":" + String(canRxMissedSnapshot) + ",";
  json += "\"canDriverRxOverrunCount\":" + String(canRxOverrunSnapshot) + ",";
  json += "\"canDriverRxErrorCounter\":" + String(canRxErrorSnapshot) + ",";
  json += "\"canDriverTxErrorCounter\":" + String(canTxErrorSnapshot) + ",";
  json += "\"canDriverBusErrorCount\":" + String(canBusErrorsSnapshot) + ",";
  json += "\"canDriverArbitrationLostCount\":" + String(canArbLostSnapshot) + ",";
  json += "\"canDriverTxFailedCount\":" + String(canTxFailedSnapshot) + ",";
  json += "\"canLastFrameTimestampUs\":" + String((unsigned long long)canLastFrameTimestampSnapshot) + ",";
  json += "\"canLastError\":" + String(canLastErrorSnapshot) + ",";
  json += "\"canLogActive\":" + String(canLoggingActive ? "true" : "false") + ",";
  json += "\"canLogFramesWritten\":" + String(canLogFramesWritten) + ",";
  json += "\"canLogQueueDrops\":" + String(canLogQueueDrops) + ",";
  json += "\"sdFileListRequests\":" + String(sdFileListRequests) + ",";
  json += "\"sdFileReadRequests\":" + String(sdFileReadRequests) + ",";
  json += "\"sdFileDownloadRequests\":" + String(sdFileDownloadRequests) + ",";
  json += "\"sdFileOperationFailures\":" + String(sdFileOperationFailures);
  json += "}";
  if (timings) {
    timings->canJsonUs = micros() - phaseStartUs;
    timings->jsonTotalUs = micros() - functionStartUs;
  }

  return json;
}

String makeEventsJson() {
  String json;
  json.reserve(2500);
  json = "{\"events\":[";

  uint8_t first = (eventHead + EVENT_HISTORY_SIZE - eventCount) % EVENT_HISTORY_SIZE;

  for (uint8_t i = 0; i < eventCount; i++) {
    uint8_t index = (first + i) % EVENT_HISTORY_SIZE;
    const DiagnosticEvent &event = eventHistory[index];

    if (i) json += ",";
    json += "{\"uptimeMs\":" + String(event.uptimeMs);
    json += ",\"uptime\":\"" + formatUptime(event.uptimeMs) + "\"";
    json += ",\"severity\":\"" + String(event.severity) + "\"";
    json += ",\"message\":\"" + jsonEscape(String(event.message)) + "\"}";
  }

  json += "]}";
  return json;
}

String makeHttpErrorsJson() {
  String json;
  json.reserve(1200);
  json = "{\"errors\":[";
  uint8_t first = (httpErrorHead + HTTP_ERROR_HISTORY_SIZE - httpErrorCount) % HTTP_ERROR_HISTORY_SIZE;
  for (uint8_t i = 0; i < httpErrorCount; i++) {
    const HttpErrorRecord &r = httpErrorHistory[(first + i) % HTTP_ERROR_HISTORY_SIZE];
    if (i) json += ",";
    json += "{\"uptimeMs\":" + String(r.uptimeMs);
    json += ",\"uptime\":\"" + formatUptime(r.uptimeMs) + "\"";
    json += ",\"method\":\"" + String(r.method) + "\"";
    json += ",\"uri\":\"" + jsonEscape(String(r.uri)) + "\"";
    json += ",\"status\":" + String(r.statusCode) + "}";
  }
  json += "]}";
  return json;
}

String makeLoopEventsJson() {
  String json;
  json.reserve(1500);
  json = "{\"events\":[";
  uint8_t first = (loopEventHead + LOOP_EVENT_HISTORY_SIZE - loopEventCount) % LOOP_EVENT_HISTORY_SIZE;
  for (uint8_t i = 0; i < loopEventCount; i++) {
    const LoopTimingRecord &r = loopEventHistory[(first + i) % LOOP_EVENT_HISTORY_SIZE];
    if (i) json += ",";
    json += "{\"uptimeMs\":" + String(r.uptimeMs);
    json += ",\"uptime\":\"" + formatUptime(r.uptimeMs) + "\"";
    json += ",\"gapUs\":" + String(r.gapUs);
    json += ",\"durationUs\":" + String(r.durationUs);
    json += ",\"httpStatus\":" + String(r.relatedHttpStatus);
    json += ",\"httpRoute\":\"" + jsonEscape(String(r.relatedHttpRoute)) + "\"}";
  }
  json += "]}";
  return json;
}

// -----------------------------------------------------------------------------
// Browser dashboard
// -----------------------------------------------------------------------------

static const char DASHBOARD_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>SD-CANbus-Logger</title>
<style>
:root{font-family:Arial,sans-serif;color:#202833;background:#f2f4f7}
body{margin:0;padding:18px}
main{max-width:1180px;margin:auto}
.page-nav{display:flex;flex-wrap:wrap;gap:6px;margin:0 0 16px;padding:8px;background:#e7ebf2;border-radius:10px}
.page-nav button{margin:0;padding:9px 12px;background:#475467}
.page-nav button.active{background:#155eef}
.page-panel{display:none}
.page-panel.active{display:block}
.page-heading{margin:2px 0 12px}
.page-description{color:#667085;font-size:.88rem;margin:-6px 0 14px}
.page-grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(290px,1fr));gap:12px;align-items:start}
.page-grid>.card{margin:0}
.page-grid>.card:only-child{max-width:none}
@media(max-width:600px){body{padding:10px}.page-nav{gap:4px}.page-nav button{font-size:.82rem;padding:8px 9px}}
h1{font-size:1.55rem;margin:0 0 4px}
h2{font-size:1.12rem;margin:0 0 12px}
h3{font-size:1rem;margin:0 0 9px}
.sub,.muted{color:#667085}
.sub{margin:0 0 16px}
.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(270px,1fr));gap:12px}
.card{background:#fff;border:1px solid #d9dee7;border-radius:10px;padding:15px;margin:0 0 12px}
.row{display:flex;justify-content:space-between;gap:12px;padding:6px 0;border-bottom:1px solid #edf0f4}
.row:last-child{border-bottom:0}
.file-size-setting{display:flex;flex-wrap:wrap;align-items:center;gap:8px;margin:12px 0 4px}
.file-size-setting label{font-weight:600}
.file-size-setting input{width:88px;padding:8px;border:1px solid #cfd4dc;border-radius:6px;font-size:1rem}
.file-actions{display:flex;flex-wrap:wrap;gap:4px}
.file-actions button{margin:2px;padding:7px 10px;font-size:.85rem}
.value{font-weight:600;text-align:right;overflow-wrap:anywhere}
.health{font-size:1.05rem;font-weight:700}
button{background:#155eef;color:#fff;border:0;border-radius:7px;padding:10px 14px;font-size:.95rem;margin:5px 5px 5px 0;cursor:pointer}
button.secondary{background:#475467}
table{width:100%;border-collapse:collapse;font-size:.86rem}
td,th{text-align:left;padding:7px;border-bottom:1px solid #edf0f4;vertical-align:top}
th{color:#667085}
#message{min-height:1.2em;color:#344054}
.small{font-size:.83rem}
.tx-field-err{border:2px solid #d92d20!important;background:#fef3f2!important;color:#b42318}
.tx-status-err{color:#b42318!important;font-weight:600}
pre{white-space:pre-wrap;overflow-wrap:anywhere;background:#f8fafc;padding:10px;border-radius:6px}
</style>
</head>
<body>
<main>
<h1>SD-CANbus-Logger</h1>
<p class="sub">Browser interface - __FIRMWARE_VERSION__</p>
<nav class="page-nav" aria-label="Main navigation">
  <button type="button" data-page="overview" onclick="showPage('overview')">Overview</button>
  <button type="button" data-page="can" onclick="showPage('can')">CAN Monitor</button>
  <button type="button" data-page="tx" onclick="showPage('tx')">CAN Transmit</button>
  <button type="button" data-page="obd" onclick="showPage('obd')">OBD-II</button>
  <button type="button" data-page="logging" onclick="showPage('logging')">CAN Logging</button>
  <button type="button" data-page="diagnostics" onclick="showPage('diagnostics')">Hardware Diagnostics</button>
  <button type="button" data-page="system" onclick="showPage('system')">System</button>
  <button type="button" data-page="files" onclick="showPage('files')">Files &amp; Tools</button>
  <button type="button" data-page="help" onclick="showPage('help')">Help / About</button>
</nav>
<div id="pageHost"></div>

<div class="grid" id="legacyCardGrid">
  <section class="card">
    <h2>Hardware diagnostics</h2>
    <p class="small muted">Run individual checks. The LED test requires visual confirmation; CAN silence is reported as a warning, not a hardware failure.</p>
    <div>
      <button onclick="runDiagnostic('led')">LED</button>
      <button onclick="runDiagnostic('sd')">SD</button>
      <button onclick="runDiagnostic('can')">CAN activity</button>
      <button onclick="runDiagnostic('wifi')">Wi-Fi</button>
      <button class="secondary" onclick="refreshDiagnostics()">Refresh</button>
    </div>
    <div id="diagnosticTests" class="small">Loading diagnostic results...</div>
    <div id="diagnosticConfirm" hidden>
      <p>Inspect the LED output. Did the LED pulse red, then green, then blue (three pulses per color)?</p>
      <button onclick="confirmDiagnostic('pass')">Pass</button>
      <button class="secondary" onclick="confirmDiagnostic('fail')">Fail</button>
    </div>
    <p id="diagnosticMessage" class="small"></p>
  </section>

  <section class="card">
    <h2>System health</h2>
    <div class="row"><span>Overall</span><span class="health" id="health">--</span></div>
    <div class="row"><span>Assessment</span><span class="value" id="healthDetails">--</span></div>
    <div class="row"><span>Firmware</span><span class="value" id="firmware">--</span></div>
    <div class="row"><span>Build</span><span class="value" id="build">--</span></div>
    <div class="row"><span>Uptime</span><span class="value" id="uptime">--</span></div>
    <div class="row"><span>Reset reason</span><span class="value" id="resetReason">--</span></div>
  </section>

  <section class="card">
    <h2>Device identity</h2>
    <div class="row"><span>Chip</span><span class="value" id="chip">--</span></div>
    <div class="row"><span>Revision</span><span class="value" id="chipRevision">--</span></div>
    <div class="row"><span>CPU</span><span class="value" id="cpu">--</span></div>
    <div class="row"><span>Flash</span><span class="value" id="flash">--</span></div>
    <div class="row"><span>Arduino core</span><span class="value" id="arduinoCore">--</span></div>
    <div class="row"><span>ESP-IDF</span><span class="value" id="espIdf">--</span></div>
  </section>

  <section class="card">
    <h2>Memory</h2>
    <div class="row"><span>Free heap</span><span class="value" id="heapFree">--</span></div>
    <div class="row"><span>Minimum free heap</span><span class="value" id="heapMinimum">--</span></div>
    <div class="row"><span>Largest free block</span><span class="value" id="heapLargestBlock">--</span></div>
    <div class="row"><span>Internal free heap</span><span class="value" id="heapInternalFree">--</span></div>
    <div class="row"><span>Fragmentation indicator</span><span class="value" id="heapFragmentationPercent">--</span></div>
  </section>

  <section class="card">
    <h2>Wi-Fi access point</h2>
    <div class="row"><span>Status</span><span class="value" id="apStarted">--</span></div>
    <div class="row"><span>SSID</span><span class="value" id="apSsid">--</span></div>
    <div class="row"><span>IP</span><span class="value" id="apIp">--</span></div>
    <div class="row"><span>Clients</span><span class="value" id="apClients">--</span></div>
  </section>

  <section class="card">
    <h2>Infrastructure Wi-Fi</h2>
    <div class="row"><span>Configured SSID</span><span class="value" id="staSsid">--</span></div>
    <div class="row"><span>Connection</span><span class="value" id="staConnected">--</span></div>
    <div class="row"><span>IP address</span><span class="value" id="staIp">--</span></div>
    <div class="row"><span>RSSI</span><span class="value" id="staRssi">--</span></div>
    <div class="row"><span>Connect attempts</span><span class="value" id="staAttempts">--</span></div>
    <div class="row"><span>Disconnects</span><span class="value" id="staDisconnects">--</span></div>
    <div class="row"><span>mDNS</span><span class="value" id="mdnsStarted">--</span></div>
    <p class="small muted">Configure infrastructure Wi-Fi through the USB serial command interface.</p>
  </section>

  <section class="card">
    <h2>Fault diagnostics</h2>
    <div class="row"><span>Active faults</span><span class="value" id="faultActiveCount">--</span></div>
    <div class="row"><span>LED indication</span><span class="value" id="ledState">--</span></div>
    <div class="row"><span>Fault log</span><span class="value" id="faultLogReady">--</span></div>
    <div class="row"><span>Queued events / drops</span><span class="value" id="faultQueue">--</span></div>
    <div id="activeFaults" class="small muted">Loading active faults...</div>
    <div id="faultEvents" class="small muted">Loading fault history...</div>
  </section>

  <section class="card">
    <h2>microSD</h2>
    <div class="row"><span>Mount status</span><span class="value" id="sdReady">--</span></div>
    <div class="row"><span>Card type</span><span class="value" id="sdCardType">--</span></div>
    <div class="row"><span>Card capacity</span><span class="value" id="sdCardMB">--</span></div>
    <div class="row"><span>Filesystem total</span><span class="value" id="sdTotalMB">--</span></div>
    <div class="row"><span>Filesystem used</span><span class="value" id="sdUsedMB">--</span></div>
    <div class="row"><span>Filesystem free</span><span class="value" id="sdFreeMB">--</span></div>
    <div class="row"><span>Mount failures</span><span class="value" id="sdMountFailures">--</span></div>
  </section>

  <section class="card">
    <h2>SD operation diagnostics</h2>
    <div class="row"><span>Test result</span><span class="value" id="sdTestResult">--</span></div>
    <div class="row"><span>Test count</span><span class="value" id="sdTestCount">--</span></div>
    <div class="row"><span>Test duration</span><span class="value" id="sdTestDurationMs">--</span></div>
    <div class="row"><span>Write operations / failures</span><span class="value" id="sdWrites">--</span></div>
    <div class="row"><span>Last / max write</span><span class="value" id="sdWriteTiming">--</span></div>
    <div class="row"><span>Average write</span><span class="value" id="sdAverageWriteMs">--</span></div>
    <div class="row"><span>Read operations / failures</span><span class="value" id="sdReads">--</span></div>
    <div class="row"><span>Last / max read</span><span class="value" id="sdReadTiming">--</span></div>
  </section>

  <section class="card">
    <h2>HTTP diagnostics</h2>
    <div class="row"><span>Total requests</span><span class="value" id="httpRequests">--</span></div>
    <div class="row"><span>Status requests</span><span class="value" id="httpStatusRequests">--</span></div>
    <div class="row"><span>Browser-reported fetch errors</span><span class="value" id="httpClientErrorReports">--</span></div>
    <div class="row"><span>HTTP error responses</span><span class="value" id="httpErrorResponses">--</span></div>
    <div class="row"><span>Last route / status</span><span class="value" id="httpLastRoute">--</span></div>
    <div class="row"><span>Last handler time / route</span><span class="value" id="httpTiming">--</span></div>
    <div class="row"><span>Maximum handler time / route</span><span class="value" id="httpMaxTiming">--</span></div>
    <div class="row"><span>Root build last / max (since boot, not reset)</span><span class="value" id="httpRootBuildTiming">--</span></div>
    <div class="row"><span>Root send last / max (since boot, not reset)</span><span class="value" id="httpRootSendTiming">--</span></div>
    <div class="row"><span>Root body last / max / status</span><span class="value" id="httpRootBodyStatus">--</span></div>
    <div class="row"><span>Root header socket write: accepted / requested; last / max time</span><span class="value" id="httpRootHeaderWrite">--</span></div>
    <div class="row"><span>Root body socket write: accepted / requested; last / max time</span><span class="value" id="httpRootBodyWrite">--</span></div>
    <div id="httpErrors" class="small muted">No HTTP error history loaded.</div>
  </section>

  <section class="card">
    <h2>Main-loop diagnostics</h2>
    <div class="row"><span>Loop iterations</span><span class="value" id="loopCount">--</span></div>
    <div class="row"><span>Last / max loop duration</span><span class="value" id="loopDuration">--</span></div>
    <div class="row"><span>Last / max loop gap</span><span class="value" id="loopGap">--</span></div>
    <div class="row"><span>Timing events captured</span><span class="value" id="loopTimingEvents">--</span></div>
    <div id="loopEvents" class="small muted">No loop timing history loaded.</div>
    <div class="row"><span>Diagnostic events retained</span><span class="value" id="eventCount">--</span></div>
  </section>

  <section class="card">
    <h2>CAN controller</h2>
    <div class="row"><span>Controller</span><span class="value" id="canState">--</span></div>
    <div class="row"><span>Receive task</span><span class="value" id="canRxTask">--</span></div>
    <div class="row"><span>Mode / bitrate</span><span class="value" id="canModeBitrate">Listen-only / 250 kbit/s</span></div>
    <div class="row"><span>RX / TX pins</span><span class="value">GPIO26 / GPIO27</span></div>
    <div class="row"><span>Init attempts / failures</span><span class="value" id="canInit">--</span></div>
    <div class="row"><span>Bus-off / recoveries</span><span class="value" id="canRecovery">--</span></div>
    <div class="row"><span>Frames received</span><span class="value" id="canFramesReceived">--</span></div>
    <div class="row"><span>Standard / extended / remote</span><span class="value" id="canFrameTypes">--</span></div>
    <div class="row"><span>History retained / overwritten</span><span class="value" id="canHistory">--</span></div>
    <div class="row"><span>Driver RX queue current / max</span><span class="value" id="canQueueDepth">--</span></div>
    <div class="row"><span>RX queue full alerts</span><span class="value" id="canQueueFull">--</span></div>
    <div class="row"><span>Driver missed / overrun</span><span class="value" id="canDriverLoss">--</span></div>
    <div class="row"><span>RX / TX error counters</span><span class="value" id="canErrorCounters">--</span></div>
    <div class="row"><span>Bus errors / arbitration lost</span><span class="value" id="canBusErrors">--</span></div>
    <div class="row"><span>Receive API errors</span><span class="value" id="canReceiveErrors">--</span></div>
  </section>
</div>

<section class="card">
  <h2>Diagnostic snapshot capture</h2>
  <div class="row"><span>Capture state</span><span class="value" id="diagCaptureState">--</span></div>
  <div class="row"><span>Last file</span><span class="value" id="diagCaptureFile">--</span></div>
  <div class="row"><span>Completed / failed</span><span class="value" id="diagCaptureTotals">--</span></div>
  <div class="row"><span>Coalesced triggers</span><span class="value" id="diagCaptureCoalesced">--</span></div>
  <button onclick="captureDiagnostics()">Capture Diagnostics to SD</button>
  <button class="secondary" onclick="refreshDiagnosticCapture()">Refresh capture status</button>
  <p class="small muted">Captures current system status, recent always-on events, and retained verbose records. Automatic captures are triggered by ERROR events, CAN logging queue drops, and main-loop timing threshold excursions. Snapshot writing waits until CAN logging is stopped.</p>
  <div id="diagCaptureMessage" class="small muted"></div>
</section>

<section class="card">
  <h2>Verbose diagnostic recording</h2>
  <div class="row"><span>Recorder state</span><span class="value" id="verboseState">--</span></div>
  <div class="row"><span>Records retained / capacity</span><span class="value" id="verboseRecords">--</span></div>
  <div class="row"><span>Total / overwritten</span><span class="value" id="verboseTotals">--</span></div>
  <div class="row"><span>RAM allocation</span><span class="value" id="verboseMemory">--</span></div>
  <div class="row"><span>Sample interval</span><span class="value" id="verboseInterval">--</span></div>
  <div class="row"><span>Loop event threshold</span><span class="value" id="verboseThreshold">--</span></div>
  <div class="row"><span>Recorder last / max cost</span><span class="value" id="verboseRecordCost">--</span></div>
  <div class="row"><span>Sample last / max cost</span><span class="value" id="verboseSampleCost">--</span></div>
  <button onclick="startVerbose()">Start recording</button>
  <button class="secondary" onclick="stopVerbose()">Stop</button>
  <button class="secondary" onclick="freezeVerbose()">Freeze buffer</button>
  <button class="secondary" onclick="resumeVerbose()">Resume</button>
  <button class="secondary" onclick="clearVerbose()">Clear buffer</button>
  <button class="secondary" onclick="refreshVerbose()">Refresh status</button>
  <a href="/download-verbose">Download diagnostic CSV</a>
  <p class="small muted">RAM-only circular recording. Enabled state is retained across reboot. Oldest records are overwritten when the buffer fills. Stop CAN capture before downloading diagnostics; CAN frames remain in the separate binary capture.</p>
  <div id="verboseMessage" class="small muted"></div>
</section>

<section class="card">
  <h2>CAN Transmit</h2>
  <p class="small muted">V18 supports one active transmitter. Add Frame creates another independent configuration panel; only one panel can transmit at a time in this revision.</p>
  <div id="txFrameList">
    <div class="tx-frame" data-frame="1" style="border:1px solid #8886;border-radius:10px;padding:12px;margin:8px 0">
      <h3>Frame 1</h3>
      <div class="row"><label>Frame ID</label><input class="tx-id" value="0x123" style="max-width:150px"><select class="tx-id-format"><option value="hex">Hex</option><option value="dec">Decimal</option></select></div>
      <div class="row"><label>Identifier format</label><select class="tx-extended"><option value="0">Standard (11-bit)</option><option value="1">Extended (29-bit)</option></select></div>
      <div class="row"><label>DLC</label><select class="tx-dlc"><option value="0">0</option><option value="1">1</option><option value="2">2</option><option value="3">3</option><option value="4">4</option><option value="5">5</option><option value="6">6</option><option value="7">7</option><option value="8" selected>8</option></select></div>
      <div class="row"><label>Byte entry format</label><select class="tx-byte-format"><option value="hex">Hex</option><option value="dec">Decimal</option></select></div>
      <div class="tx-bytes" style="display:grid;grid-template-columns:repeat(4,minmax(55px,1fr));gap:8px;margin:8px 0"><label>Byte 0<input class="tx-byte" data-byte="0" value="00" inputmode="text"></label><label>Byte 1<input class="tx-byte" data-byte="1" value="00" inputmode="text"></label><label>Byte 2<input class="tx-byte" data-byte="2" value="00" inputmode="text"></label><label>Byte 3<input class="tx-byte" data-byte="3" value="00" inputmode="text"></label><label>Byte 4<input class="tx-byte" data-byte="4" value="00" inputmode="text"></label><label>Byte 5<input class="tx-byte" data-byte="5" value="00" inputmode="text"></label><label>Byte 6<input class="tx-byte" data-byte="6" value="00" inputmode="text"></label><label>Byte 7<input class="tx-byte" data-byte="7" value="00" inputmode="text"></label></div>
      <div class="row"><label>Transmit rate (Hz)</label><input class="tx-rate" type="number" min="1" max="1000" value="10" style="max-width:120px"></div>
      <div class="row"><label>Transmission mode</label><select class="tx-mode"><option value="once">One-shot</option><option value="cyclic">Cyclic</option></select></div>
      <label><input class="tx-self" type="checkbox"> Self-reception (receive own transmitted frame)</label>
      <label><input class="tx-noack" type="checkbox"> No-ACK bench-test mode (does not require external ACK)</label>
      <div class="row"><button onclick="startTxFrame(this)">Send Once / Start Cyclic</button><button class="secondary" onclick="stopTx()">Stop</button></div>
      <div class="small muted tx-frame-status">Stopped</div>
    </div>
  </div>
  <button class="secondary" onclick="addTxFrame()">+ Add Frame</button>
  <button class="danger" onclick="stopTx()">STOP ALL TRANSMISSIONS</button>
  <div id="txStatus" class="small muted">TX status loading...</div>
  <p class="small muted">Normal mode requires another active CAN node to ACK. No-ACK mode is intended for bench testing and changes controller operating mode. Self-reception is separate and does not provide a CAN ACK; it also depends on the transceiver providing a TX-to-RX loopback path. Transmission is disabled after reboot.</p>
</section>

<section class="card">
  <h2>OBD-II diagnostics</h2>
  <div class="row"><span>Session</span><span class="value" id="obdState">OFF</span></div>
  <div class="row"><span>Detected CAN bitrate</span><span class="value" id="obdBitrate">--</span></div>
  <label><input type="checkbox" id="obdPoll"> Poll supported live PIDs</label>
  <label>Polling interval (ms) <input id="obdInterval" type="number" min="500" max="60000" step="500" value="1000"></label>
  <div><button onclick="startOBD()">Connect / Read</button><button class="secondary" onclick="readOBDCodes()">Read fault codes</button><button class="danger" onclick="stopOBD()">Stop OBD mode</button><button class="secondary" onclick="refreshOBD()">Refresh</button></div>
  <div id="obdMessage" class="small muted"></div>
  <h3>Standard live PIDs</h3><div id="obdPids" class="small muted">Not connected</div>
  <div class="small muted">Supported PID numbers: <span id="obdSupported">--</span></div>
  <h3>Fault codes</h3><div id="obdCodes" class="small muted">Current, pending, and permanent codes will appear here.</div>
  <p class="small muted">OBD mode probes 500 then 250 kbit/s using standard 11-bit CAN. Initial PID and current/pending/permanent code reads run once; polling is optional. When "Poll supported live PIDs" is checked, binary CAN logging to a .BIN file starts automatically once the OBD bitrate is detected and stops when OBD mode stops. Starting OBD mode is blocked while another CAN transmitter or active capture is running.</p>
</section>

<section class="card">
  <h2>CAN capture</h2>
  <div class="row"><span>Capture state</span><span class="value" id="logState">--</span></div>
  <div class="row"><span>Current file</span><span class="value" id="logFile">--</span></div>
  <div class="row"><span>Frames queued / written</span><span class="value" id="logFrames">--</span></div>
  <div class="row"><span>Queue depth / high-water</span><span class="value" id="logQueue">--</span></div>
  <div class="row"><span>Dropped / write failures</span><span class="value" id="logDrops">--</span></div>
  <div class="row"><span>Last / max write</span><span class="value" id="logTiming">--</span></div>
  <div class="file-size-setting">
    <label for="logFileSizeMiB">Maximum file size per log file (MiB, 1-64)</label>
    <input id="logFileSizeMiB" type="number" min="1" max="64" step="1" value="8">
    <button id="saveLogFileSizeButton" class="secondary" onclick="saveLogFileSize()">Save</button>
  </div>
  <div id="logFileSizeSaved" class="small muted">Saved setting: loading...</div>
  <button onclick="startCapture()">Start new capture</button>
  <button class="secondary" onclick="stopCapture()">Stop capture</button>
  <button class="secondary" onclick="refreshLogging()">Refresh capture status</button>
  <p class="small muted">Binary format V1. Files are stored in /diag as sequential CAN_XXXXX.BIN files. Capture automatically rotates to a new file at the configured size and continues logging. Change the limit only while capture is stopped. Download files for offline decoding; browser preview is not applicable.</p>
</section>

<section class="card">
  <h2>Recent CAN frames</h2>
  <div id="canFrames" class="small muted">Waiting for CAN frame history...</div>
</section>

<section class="card">
  <h2>SD verification</h2>
  <button onclick="runTest()">Run SD write/read test</button>
  <button class="secondary" onclick="refreshStatus()">Refresh status</button>
  <p id="message"></p>
</section>

<section class="card">
  <h2>SD diagnostic files</h2>
  <div class="row"><span>Directory</span><span class="value">/diag</span></div>
  <button class="secondary" onclick="refreshFiles()">Refresh file list</button>
  <div id="sdFiles" class="small muted">Loading SD files...</div>
  <label for="fileContents">File preview</label>
  <pre id="fileContents">Select a file to view its contents.</pre>
</section>

<section class="card">
  <h2>System control</h2>
  <button class="secondary" onclick="requestReset()">Restart device</button>
  <p class="small muted">An active CAN capture is stopped, drained, and closed before restart. If capture finalization cannot complete within 5 seconds, the restart is aborted. The Wi-Fi access point and dashboard will be temporarily unavailable.</p>
</section>

<section class="card">
  <h2>Boot memory checkpoints</h2>
  <p class="small muted">Captured at subsystem initialization boundaries. Values are bytes.</p>
  <div id="checkpoints">Checkpoint values are available in Serial output for this revision.</div>
</section>

<section class="card">
  <h2>Recent diagnostic events</h2>
  <button class="secondary" onclick="refreshEvents()">Refresh events</button>
  <div id="events" class="small muted">Loading...</div>
</section>

<p class="small muted">Dashboard status refresh interval: 5 seconds. Loop timing event threshold defaults to 100 ms and is configurable over Serial. Verbose diagnostic recording uses a bounded RAM circular buffer and can be enabled independently of browser navigation. CAN/TWAI defaults to 250 kbit/s listen-only mode; V18 can temporarily switch to normal or no-ACK transmit mode. CAN frames are received in a dedicated task and written to versioned binary captures under /diag using a bounded queue.</p>
</main>

<script>
let captureAccessPaused=false;
let activePageId='overview';
const dashboardPages=[
  {id:'overview',title:'Overview',description:'Device condition and key operating indicators.'},
  {id:'can',title:'CAN Monitor',description:'Live CAN reception and recent frame history.'},
  {id:'tx',title:'CAN Transmit',description:'Configure and control CAN frame transmission.'},
  {id:'obd',title:'OBD-II',description:'Read standard emissions PIDs and retrieve diagnostic trouble codes.'},
  {id:'logging',title:'CAN Logging',description:'Start, stop, and inspect binary CAN captures.'},
  {id:'diagnostics',title:'Hardware Diagnostics',description:'Run explicit hardware checks and review subsystem results.'},
  {id:'system',title:'System',description:'Network, memory, timing, fault, and firmware diagnostics.'},
  {id:'files',title:'Files & Tools',description:'Inspect diagnostic files and access maintenance functions.'},
  {id:'help',title:'Help / About',description:'Device operation, access, and firmware information.'}
];
const dashboardCardPages={
  'System health':'overview','Device identity':'overview','Memory':'overview','Fault diagnostics':'overview',
  'Recent CAN frames':'can','CAN controller':'can','CAN capture':'logging','CAN Transmit':'tx','OBD-II diagnostics':'obd',
  'Hardware diagnostics':'diagnostics','microSD':'diagnostics','SD operation diagnostics':'diagnostics','SD verification':'diagnostics',
  'Wi-Fi access point':'system','Infrastructure Wi-Fi':'system','HTTP diagnostics':'system','Main-loop diagnostics':'system',
  'Verbose diagnostic recording':'system','System control':'system','Boot memory checkpoints':'system','Recent diagnostic events':'system',
  'SD diagnostic files':'files'
};
function organizeDashboardPages(){
  const host=document.getElementById('pageHost');
  const panels={};
  dashboardPages.forEach(page=>{
    const panel=document.createElement('section');
    panel.className='page-panel';panel.id='page-'+page.id;
    const heading=document.createElement('h2');heading.className='page-heading';heading.textContent=page.title;
    const description=document.createElement('p');description.className='page-description';description.textContent=page.description;
    const grid=document.createElement('div');grid.className='page-grid';
    panel.append(heading,description,grid);host.appendChild(panel);panels[page.id]=grid;
  });
  const cards=Array.from(document.querySelectorAll('#legacyCardGrid > .card, main > .card'));
  cards.forEach(card=>{
    const heading=card.querySelector('h2');
    const title=heading?heading.textContent.trim():'';
    const target=dashboardCardPages[title]||'system';
    panels[target].appendChild(card);
  });
  const legacy=document.getElementById('legacyCardGrid');
  if(legacy)legacy.remove();
  const help=document.createElement('section');help.className='card';
  help.innerHTML='<h2>Help / About</h2><p>SD-CANbus-Logger is a local-first CAN monitoring and logging device. The browser interface is hosted by the device; internet access and a dedicated application are not required.</p><div class="row"><span>Firmware</span><span class="value">__FIRMWARE_VERSION__</span></div><div class="row"><span>Local access point</span><span class="value">192.168.4.1</span></div><div class="row"><span>mDNS</span><span class="value">sd-canbus-logger.local</span></div><p class="small muted"><strong>Known issue:</strong> mDNS hostname resolution is intermittent. A running/initialized responder does not prove that clients can resolve the hostname. Use the displayed AP or STA IP address if hostname resolution fails. AP/STA lifecycle changes are recorded to /diag/faults.csv. The responder is no longer destroyed/recreated when the STA interface joins or changes address. Query reception and response transmission counters are not exposed by the current public Arduino mDNS API.</p><p class="small muted">CAN operates at 250 kbit/s. Listen-only is the default; V18 adds operator-controlled normal and no-ACK transmit modes. Captures are stored as versioned binary files under /diag and can be converted offline with the supplied BIN-to-ASC utility. Stop capture before browsing or downloading SD files.</p><p class="small muted">Infrastructure Wi-Fi credentials are configured through the USB serial command interface. The access point remains available as a recovery interface.</p>';
  panels.help.appendChild(help);
}
function showPage(pageId){
  if(!dashboardPages.some(page=>page.id===pageId))pageId='overview';
  activePageId=pageId;
  document.querySelectorAll('.page-panel').forEach(panel=>panel.classList.toggle('active',panel.id==='page-'+pageId));
  document.querySelectorAll('.page-nav button[data-page]').forEach(button=>{
    const selected=button.dataset.page===pageId;
    button.classList.toggle('active',selected);
    if(selected)button.setAttribute('aria-current','page');else button.removeAttribute('aria-current');
  });
  refreshActivePage();
}
function refreshActivePage(){
  switch(activePageId){
    case 'overview': refreshFaults(); break;
    case 'can': refreshCanFrames(); break;
    case 'tx': refreshTxStatus(); break;
    case 'obd': refreshOBD(); break;
    case 'diagnostics': refreshDiagnostics(); break;
    case 'system': refreshFaults();refreshEvents();refreshHttpErrors();refreshLoopEvents();refreshVerbose();refreshDiagnosticCapture();break;
    case 'files': refreshFiles();break;
  }
}
function setText(id,value){document.getElementById(id).textContent=value;}
function showCaptureFilePause(){
  const host=document.getElementById('sdFiles');
  host.textContent='SD file browsing and downloads are paused while CAN capture is active. Stop capture to access files.';
  document.getElementById('fileContents').textContent='File preview is unavailable during CAN capture.';
}
function mb(v){return Number(v).toFixed(1)+' MB';}
function kb(v){return (Number(v)/1024).toFixed(1)+' KB';}
function reportBrowserError(endpoint,error){
  const detail=endpoint+': '+(error&&error.message?error.message:String(error));
  try{
    const blob=new Blob([detail],{type:'text/plain'});
    if(navigator.sendBeacon) navigator.sendBeacon('/api/client-error',blob);
  }catch(e){}
}
async function fetchJson(url){
  const controller=new AbortController();
  const timeout=setTimeout(()=>controller.abort(),5000);
  try{
    const response=await fetch(url,{cache:'no-store',signal:controller.signal});
    if(!response.ok) throw new Error('HTTP '+response.status);
    return await response.json();
  }finally{clearTimeout(timeout);}
}
async function refreshFiles(){
  const host=document.getElementById('sdFiles');
  if(captureAccessPaused){showCaptureFilePause();return;}
  try{
    const data=await fetchJson('/api/files?path=%2Fdiag');
    host.replaceChildren();
    if(!data.entries.length){host.textContent='No files found.';return;}
    data.entries.forEach(entry=>{
      const row=document.createElement('div');
      row.className='row';
      const name=document.createElement('span');
      name.textContent=entry.name+(entry.directory?'/':'');
      const actions=document.createElement('span');
      actions.className='value file-actions';
      if(!entry.directory){
        const isBinary=entry.name.toLowerCase().endsWith('.bin');
        if(!isBinary){
          const view=document.createElement('button');view.className='secondary';view.textContent='View';
          view.onclick=()=>viewFile(entry.name);
          actions.append(view);
        }
        const download=document.createElement('button');download.textContent='Download';
        download.onclick=()=>{if(captureAccessPaused){setText('message','Stop CAN capture before downloading SD files.');return;}window.location.href='/download?path='+encodeURIComponent(entry.name.startsWith('/')?entry.name:'/diag/'+entry.name);};
        actions.append(download);
        const remove=document.createElement('button');remove.className='secondary';remove.textContent='Delete';
        remove.onclick=()=>deleteSDFile(entry.name);
        actions.append(remove);
      }else{actions.textContent='Directory';}
      row.append(name,actions);host.appendChild(row);
    });
  }catch(e){host.textContent='File listing failed: '+e.message;}
}
async function deleteSDFile(name){
  if(captureAccessPaused){setText('message','Stop CAN capture before deleting SD files.');return;}
  const path=name.startsWith('/')?name:'/diag/'+name;
  if(!confirm('Permanently delete '+path+'? This cannot be undone.'))return;
  try{
    const response=await fetch('/api/file/delete',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:'path='+encodeURIComponent(path)});
    const result=await response.json();
    if(!response.ok)throw new Error(result.error||('HTTP '+response.status));
    setText('message','Deleted '+path+'.');
    await refreshFiles();
    refreshStatus();
  }catch(e){setText('message','Delete failed for '+path+': '+e.message);}
}
async function viewFile(name){
  if(captureAccessPaused){setText('fileContents','File preview is unavailable during CAN capture.');return;}
  if(name.toLowerCase().endsWith('.bin')){setText('fileContents','Binary CAN captures cannot be displayed as text. Download the file and convert it to ASC using the supplied converter.');return;}
  const path=name.startsWith('/')?name:'/diag/'+name;
  const preview=document.getElementById('fileContents');
  preview.textContent='Loading '+path+'...';
  try{
    const response=await fetch('/api/file?path='+encodeURIComponent(path),{cache:'no-store'});
    if(!response.ok) throw new Error('HTTP '+response.status);
    preview.textContent=await response.text();
  }catch(e){preview.textContent='File view failed: '+e.message;}
}
async function requestReset(){
  if(!confirm('Restart SD-CANbus-Logger now? If CAN capture is active, it will be stopped and finalized first. The dashboard connection will be interrupted.')) return;
  try{
    const response=await fetch('/api/reset',{method:'POST'});
    if(!response.ok) throw new Error('HTTP '+response.status);
    setText('message','Restart requested. Reconnect after the device boots.');
  }catch(e){setText('message','Restart request failed: '+e.message);}
}
async function refreshLogging(){
  try{
    const s=await fetchJson('/api/logging');
    const busy=!!(s.active||s.stopping||s.rotating);
    const wasPaused=captureAccessPaused;
    captureAccessPaused=busy;
    if(captureAccessPaused)showCaptureFilePause();
    else if(wasPaused)refreshFiles();
    setText('logState',s.rotating?'ROTATING FILE':(s.active?'RECORDING':(s.stopping?'STOPPING / DRAINING':'STOPPED')));
    setText('logFile',s.file||'None');
    setText('logFrames',s.framesQueued+' / '+s.framesWritten+' total; '+s.currentFileRecords+' / '+s.maxRecords+' this file');
    const sizeInput=document.getElementById('logFileSizeMiB');
    const saveButton=document.getElementById('saveLogFileSizeButton');
    if(sizeInput){sizeInput.disabled=busy;if(document.activeElement!==sizeInput || busy)sizeInput.value=s.fileSizeMiB;}
    if(saveButton)saveButton.disabled=busy;
    setText('logFileSizeSaved','Saved setting: '+s.fileSizeMiB+' MiB'+(busy?' (locked during capture)':' (change applies to the next capture)'));
    setText('logQueue',s.queueDepth+' / '+s.queueHighWater);
    setText('logDrops',s.queueDrops+' / '+s.writeFailures);
    setText('logTiming',s.lastWriteMs+' / '+s.maxWriteMs+' ms; file '+s.currentFileSizeBytes+' / '+s.maxFileSizeBytes+' bytes; rotations '+s.rotationCount);
  }catch(e){setText('logState','Unavailable: '+e.message);}
}
async function saveLogFileSize(){
  const input=document.getElementById('logFileSizeMiB');
  const mib=Number(input.value);
  if(!Number.isInteger(mib)||mib<1||mib>64){setText('message','File size must be a whole number from 1 to 64 MiB.');return;}
  const button=document.getElementById('saveLogFileSizeButton');
  if(button)button.disabled=true;
  try{
    const r=await fetch('/api/logging/config',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:'fileSizeMiB='+encodeURIComponent(mib)});
    const s=await r.json();
    if(!r.ok)throw new Error(s.error||('HTTP '+r.status));
    input.value=s.fileSizeMiB;
    setText('message','Saved file-size limit: '+s.fileSizeMiB+' MiB. It will be used for the next capture.');
    await refreshLogging();
  }catch(e){setText('message','File-size change rejected: '+e.message);await refreshLogging();}
  finally{if(button)button.disabled=captureAccessPaused;}
}

async function startCapture(){
  if(!confirm('Start a new CAN capture file on the SD card?'))return;
  try{const r=await fetch('/api/logging/start',{method:'POST'});const s=await r.json();if(!r.ok)throw new Error('HTTP '+r.status);captureAccessPaused=true;showCaptureFilePause();setText('message','Capture started: '+s.file);refreshLogging();}
  catch(e){setText('message','Start capture failed: '+e.message);}
}
async function stopCapture(){
  if(!confirm('Stop CAN capture and finalize the file?'))return;
  try{const r=await fetch('/api/logging/stop',{method:'POST'});const s=await r.json();if(!r.ok)throw new Error('HTTP '+r.status);captureAccessPaused=false;setText('message','Capture stopped and file finalized. Refreshing SD file list.');refreshLogging();refreshFiles();}
  catch(e){setText('message','Stop capture failed: '+e.message);}
}

let txFrameCounter=1;
function addTxFrame(){
  const first=document.querySelector('.tx-frame');
  const clone=first.cloneNode(true);
  txFrameCounter++;
  clone.dataset.frame=String(txFrameCounter);
  clone.querySelector('h3').textContent='Frame '+txFrameCounter;
  clone.querySelector('.tx-id').value='0x123';
  clone.querySelectorAll('.tx-field-err').forEach(el=>el.classList.remove('tx-field-err'));
  clone.querySelectorAll('.tx-byte').forEach(input=>input.value='00');
  const cloneStatus=clone.querySelector('.tx-frame-status');
  cloneStatus.classList.remove('tx-status-err');
  cloneStatus.textContent='Configuration only; select this panel to transmit';
  document.getElementById('txFrameList').appendChild(clone);
}
function parseTxNumber(text,format){
  const value=String(text).trim();
  if(!value)return NaN;
  if(format==='hex'){
    const digits=value.replace(/^0x/i,'');
    if(!/^[0-9a-f]+$/i.test(digits))return NaN;
    return Number.parseInt(digits,16);
  }
  if(!/^\d+$/.test(value))return NaN;
  return Number.parseInt(value,10);
}
async function startTxFrame(button){
  const panel=button.closest('.tx-frame');
  const statusEl=panel.querySelector('.tx-frame-status');
  panel.querySelectorAll('.tx-field-err').forEach(el=>el.classList.remove('tx-field-err'));
  statusEl.classList.remove('tx-status-err');
  const idInput=panel.querySelector('.tx-id');
  const idFormat=panel.querySelector('.tx-id-format').value;
  const extended=panel.querySelector('.tx-extended').value==='1';
  const dlcInput=panel.querySelector('.tx-dlc');
  const rateInput=panel.querySelector('.tx-rate');
  const format=panel.querySelector('.tx-byte-format').value;
  const id=parseTxNumber(idInput.value,idFormat);
  const maxId=extended?0x1FFFFFFF:0x7FF;
  const dlc=Number(dlcInput.value);
  const rate=Number(rateInput.value);
  const errs=[];
  if(!Number.isInteger(id)){
    idInput.classList.add('tx-field-err');
    errs.push(idFormat==='hex'?'Frame ID must be of the form: 0x123 (hex 0x0-0x'+(extended?'1FFFFFFF':'7FF')+')':'Frame ID must be a decimal integer (0-'+(extended?'536870911':'2047')+')');
  }else if(id<0||id>maxId){
    idInput.classList.add('tx-field-err');
    errs.push('Frame ID out of range for '+(extended?'Extended 29-bit (0x0-0x1FFFFFFF)':'Standard 11-bit (0x0-0x7FF / 0-2047)'));
  }
  if(!Number.isInteger(dlc)||dlc<0||dlc>8){
    dlcInput.classList.add('tx-field-err');
    errs.push('DLC must be an integer from 0 to 8');
  }
  if(!Number.isInteger(rate)||rate<1||rate>1000){
    rateInput.classList.add('tx-field-err');
    errs.push('Transmit rate must be a whole number from 1 to 1000 Hz');
  }
  const params=new URLSearchParams({id:String(id),extended:extended?'1':'0',dlc:String(dlc),rate:String(rate),cyclic:panel.querySelector('.tx-mode').value==='cyclic'?'1':'0',self:panel.querySelector('.tx-self').checked?'1':'0',noAck:panel.querySelector('.tx-noack').checked?'1':'0'});
  for(let i=0;i<8;i++){
    const byteInput=panel.querySelector('.tx-byte[data-byte="'+i+'"]');
    const value=parseTxNumber(byteInput.value,format);
    if(!Number.isInteger(value)||value<0||value>255){
      byteInput.classList.add('tx-field-err');
      errs.push(format==='hex'?'Byte '+i+' must be hex of the form 0x00 or 00 (0x00-0xFF)':'Byte '+i+' must be a decimal integer (0-255)');
    }else{
      params.set('b'+i,String(value));
    }
  }
  if(errs.length){
    statusEl.classList.add('tx-status-err');
    statusEl.textContent=errs.join(' | ');
    return;
  }
  statusEl.textContent='Submitting configuration...';
  try{
    const response=await fetch('/api/tx/start',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:params});
    const result=await response.json();
    if(!response.ok)throw new Error(result.error||'HTTP '+response.status);
    statusEl.textContent='Accepted; controller mode transition pending';
    await refreshTxStatus();
  }catch(e){statusEl.classList.add('tx-status-err');statusEl.textContent='TX start rejected: '+e.message;}
}
async function stopTx(){
  document.querySelectorAll('.tx-frame .tx-field-err').forEach(el=>el.classList.remove('tx-field-err'));
  document.querySelectorAll('.tx-frame-status').forEach(el=>el.classList.remove('tx-status-err'));
  try{const response=await fetch('/api/tx/stop',{method:'POST'});if(!response.ok)throw new Error('HTTP '+response.status);await refreshTxStatus();}
  catch(e){setText('txStatus','Stop request failed: '+e.message);}
}
async function refreshTxStatus(){
  try{
    const s=await fetchJson('/api/tx');
    setText('txStatus','State: '+s.state+' | TWAI mode: '+s.mode+' | Submitted / successful / failed: '+s.submitted+' / '+s.succeeded+' / '+s.failed+' | Queue busy: '+s.busy+' | Last error: '+s.lastError);
    document.querySelectorAll('.tx-frame-status').forEach(el=>{if(s.active){el.classList.remove('tx-status-err');el.textContent='TX active: '+s.state;}else if(s.state==='STOPPED'&&!el.classList.contains('tx-status-err'))el.textContent='Stopped';});
  }catch(e){setText('txStatus','TX status unavailable: '+e.message);}
}

async function refreshOBD(){
  try{
    const s=await fetchJson('/api/obd');
    setText('obdState',s.state+(s.lastError?' — '+s.lastError:''));
    setText('obdBitrate',s.bitrate?s.bitrate/1000+' kbit/s':'Not detected');
    const pids=document.getElementById('obdPids');
    if(!s.pids.length)pids.textContent='No supported PID values received yet.';
    else pids.textContent=s.pids.map(p=>{
      const a=p.bytes, raw=a.length>1?a[0]*256+a[1]:a[0];let v=a.map(x=>Number(x).toString(16).toUpperCase().padStart(2,'0')).join(' '),unit='';
      switch(p.pid){case 4:v=(a[0]*100/255).toFixed(1);unit='%';break;case 5:case 15:case 70:case 92:v=(a[0]-40).toFixed(0);unit=' °C';break;case 6:case 7:case 8:case 9:v=((a[0]-128)*100/128).toFixed(1);unit='%';break;case 10:v=String(a[0]*3);unit=' kPa';break;case 11:case 51:v=String(a[0]);unit=' kPa';break;case 12:v=(raw/4).toFixed(0);unit=' rpm';break;case 13:v=String(a[0]);unit=' km/h';break;case 14:v=(a[0]/2-64).toFixed(1);unit=' °';break;case 16:v=(raw/100).toFixed(2);unit=' g/s';break;case 17:case 47:case 73:case 76:v=(a[0]*100/255).toFixed(1);unit='%';break;case 31:v=String(raw);unit=' s';break;case 33:v=String(raw);unit=' km';break;case 66:v=(raw/1000).toFixed(3);unit=' V';break;case 1:case 3:v+=' (hex)';break;default:v+=' (hex)';}
      return p.name+': '+v+unit;
    }).join('\n');pids.style.whiteSpace='pre-wrap';
    const c=s.dtcs, lines=[];[['Current',c.current],['Pending',c.pending],['Permanent',c.permanent]].forEach(([n,a])=>lines.push(n+': '+(a.length?a.join(', '):'None reported')));
    setText('obdCodes',lines.join('\n'));document.getElementById('obdCodes').style.whiteSpace='pre-wrap';
    setText('obdSupported',s.supported.map(x=>'0x'+Number(x).toString(16).toUpperCase().padStart(2,'0')).join(', ')||'None reported');
    document.getElementById('obdPoll').checked=s.polling;
  }catch(e){setText('obdState','Unavailable: '+e.message);}
}
async function startOBD(){
  const interval=Number(document.getElementById('obdInterval').value);
  if(!Number.isInteger(interval)||interval<500||interval>60000){setText('obdMessage','Polling interval must be 500–60000 ms.');return;}
  const pollChecked=document.getElementById('obdPoll').checked;
  try{const b=new URLSearchParams({poll:pollChecked?'1':'0',interval:String(interval)});const r=await fetch('/api/obd/start',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:b});if(!r.ok)throw new Error('HTTP '+r.status);setText('obdMessage',pollChecked?'OBD session requested; probing 500 then 250 kbit/s (auto-logging to .BIN once connected).':'OBD session requested; probing 500 then 250 kbit/s.');await refreshOBD();await refreshLogging();}catch(e){setText('obdMessage','Could not start OBD: '+e.message);}
}
async function readOBDCodes(){try{const r=await fetch('/api/obd/codes',{method:'POST'});if(!r.ok)throw new Error('HTTP '+r.status);setText('obdMessage','Reading current, pending, and permanent fault codes.');}catch(e){setText('obdMessage','Code read failed: '+e.message);}}
async function stopOBD(){try{const r=await fetch('/api/obd/stop',{method:'POST'});if(!r.ok)throw new Error('HTTP '+r.status);setText('obdMessage','OBD mode stopping; any auto-started .BIN log will finalize and CAN will return to 250 kbit/s listen-only.');await refreshLogging();}catch(e){setText('obdMessage','Stop failed: '+e.message);}}

async function refreshCanFrames(){
  const host=document.getElementById('canFrames');
  try{
    const result=await fetchJson('/api/can-frames');
    if(!result.frames.length){host.textContent='No CAN frames received. Connect a CAN bus to exercise reception.';return;}
    const lines=result.frames.slice().reverse().map(f=>{
      const id='0x'+Number(f.id).toString(16).toUpperCase().padStart(f.extended?8:3,'0');
      const data=f.remote?'RTR':f.data.map(b=>Number(b).toString(16).toUpperCase().padStart(2,'0')).join(' ');
      return f.timestampUs+' us  '+(f.direction||'RX')+'  '+id+'  '+(f.extended?'EXT':'STD')+'  DLC '+f.dlc+'  '+data;
    });
    host.textContent=lines.join('\n');
    host.style.whiteSpace='pre-wrap';
  }catch(e){host.textContent='CAN frame history unavailable: '+e.message;}
}

async function refreshDiagnosticCapture(){
  try{
    const s=await fetchJson('/api/diag-capture/status');
    setText('diagCaptureState',s.writing?'WRITING':(s.pending?'PENDING':'IDLE'));
    setText('diagCaptureFile',s.file||'None');
    setText('diagCaptureTotals',s.completed+' / '+s.failures);
    setText('diagCaptureCoalesced',s.coalesced);
  }catch(e){setText('diagCaptureState','Unavailable: '+e.message);}
}
async function captureDiagnostics(){
  try{
    const r=await fetch('/api/diag-capture',{method:'POST'});
    const s=await r.json();
    if(!r.ok)throw new Error('HTTP '+r.status+'; capture may already be pending or SD unavailable');
    setText('diagCaptureMessage','Capture accepted. It will be written after CAN logging stops.');
    await refreshDiagnosticCapture();
  }catch(e){setText('diagCaptureMessage','Capture request failed: '+e.message);}
}

async function refreshVerbose(){
  try{
    const s=await fetchJson('/api/verbose');
    setText('verboseState',!s.enabled?'DISABLED':(s.frozen?'FROZEN':'RECORDING'));
    setText('verboseRecords',s.records+' / '+s.capacity);
    setText('verboseTotals',s.total+' / '+s.overwritten);
    setText('verboseMemory',s.bufferBytes+' bytes');
    setText('verboseInterval',s.sampleIntervalMs+' ms');
    setText('verboseThreshold',s.loopThresholdMs+' ms');
    setText('verboseRecordCost',s.lastRecordCostUs+' / '+s.maxRecordCostUs+' us');
    setText('verboseSampleCost',s.lastSampleCostUs+' / '+s.maxSampleCostUs+' us');
  }catch(e){setText('verboseState','Unavailable: '+e.message);}
}
async function verboseAction(path,description){
  try{
    const r=await fetch(path,{method:'POST'});
    if(!r.ok)throw new Error('HTTP '+r.status);
    const s=await r.json();
    setText('verboseMessage',description+'; '+s.records+' records retained.');
    await refreshVerbose();
  }catch(e){setText('verboseMessage','Verbose recorder request failed: '+e.message);}
}
function startVerbose(){verboseAction('/api/verbose/start','Recording enabled');}
function stopVerbose(){verboseAction('/api/verbose/stop','Recording disabled');}
function freezeVerbose(){verboseAction('/api/verbose/freeze','Buffer frozen');}
function resumeVerbose(){verboseAction('/api/verbose/resume','Recording resumed');}
function clearVerbose(){if(confirm('Clear the retained verbose diagnostic records?'))verboseAction('/api/verbose/clear','Buffer cleared');}

async function refreshDiagnostics(){
  try{
    const data=await fetchJson('/api/diagnostics');
    const host=document.getElementById('diagnosticTests');
    host.replaceChildren();
    data.tests.forEach(test=>{
      const row=document.createElement('div');
      row.className='row';
      const label=document.createElement('span');
      label.textContent=test.name;
      const value=document.createElement('span');
      value.className='value';
      value.textContent=test.state+' / '+test.result+' — '+test.detail;
      row.append(label,value);
      host.appendChild(row);
    });
    document.getElementById('diagnosticConfirm').hidden=
      !(data.tests.some(t=>t.id==='led'&&t.state==='AWAITING_CONFIRMATION'));
    if(data.active) setText('diagnosticMessage','Running: '+data.active);
  }catch(e){
    setText('diagnosticMessage','Diagnostic status unavailable: '+e.message);
  }
}
async function runDiagnostic(testId){
  setText('diagnosticMessage','Starting '+testId+' diagnostic...');
  try{
    const response=await fetch('/api/diagnostics/run',{
      method:'POST',
      headers:{'Content-Type':'application/x-www-form-urlencoded'},
      body:'test='+encodeURIComponent(testId)
    });
    const data=await response.json();
    if(!response.ok) throw new Error('HTTP '+response.status);
    setText('diagnosticMessage',testId+' diagnostic accepted.');
    await refreshDiagnostics();
  }catch(e){
    setText('diagnosticMessage','Diagnostic request rejected: '+e.message);
    await refreshDiagnostics();
  }
}
async function confirmDiagnostic(result){
  try{
    const response=await fetch('/api/diagnostics/confirm',{
      method:'POST',
      headers:{'Content-Type':'application/x-www-form-urlencoded'},
      body:'result='+encodeURIComponent(result)
    });
    if(!response.ok) throw new Error('HTTP '+response.status);
    setText('diagnosticMessage','LED result recorded: '+result.toUpperCase());
    await refreshDiagnostics();
  }catch(e){setText('diagnosticMessage','LED confirmation failed: '+e.message);}
}

async function refreshStatus(){
  try{
    const s=await fetchJson('/api/status');
    setText('health',s.health);
    setText('healthDetails',s.healthDetails);
    setText('firmware',s.firmware);
    setText('build',s.build);
    setText('uptime',s.uptime);
    setText('resetReason',s.resetReason);
    setText('chip',s.chip);
    setText('chipRevision',s.chipRevision);
    setText('cpu',s.cpuMHz+' MHz');
    setText('flash',s.flashMB+' MB');
    setText('arduinoCore',s.arduinoCore);
    setText('espIdf',s.espIdf);
    setText('heapFree',kb(s.heapFree));
    setText('heapMinimum',kb(s.heapMinimum));
    setText('heapLargestBlock',kb(s.heapLargestBlock));
    setText('heapInternalFree',kb(s.heapInternalFree));
    setText('heapFragmentationPercent',s.heapFragmentationPercent+'%');
    setText('apStarted',s.apStarted?'RUNNING':'FAILED');
    setText('apSsid',s.apSsid);
    setText('apIp',s.apIp);
    setText('apClients',s.apClients);
    setText('staSsid',s.staConfigured?s.staSsid:'Not configured');
    setText('staConnected',s.staState|| (s.staConnected?'CONNECTED':'DISCONNECTED'));
    setText('staIp',s.staIp);
    setText('staRssi',s.staConnected?s.staRssi+' dBm':'N/A');
    setText('staAttempts',s.staAttempts);
    setText('staDisconnects',s.staDisconnects);
    setText('mdnsStarted',s.mdnsStarted?s.mdnsHostname+' (initialized; runtime unverified)':'Not initialized');
    setText('sdReady',s.sdReady?'MOUNTED':'NOT MOUNTED');
    setText('sdCardType',s.sdCardType);
    setText('sdCardMB',mb(s.sdCardMB));
    setText('sdTotalMB',mb(s.sdTotalMB));
    setText('sdUsedMB',mb(s.sdUsedMB));
    setText('sdFreeMB',mb(s.sdFreeMB));
    setText('sdMountFailures',s.sdMountFailures);
    setText('sdTestResult',s.sdTestResult);
    setText('sdTestCount',s.sdTestCount);
    setText('sdTestDurationMs',s.sdTestDurationMs+' ms');
    setText('sdWrites',s.sdWriteOperations+' / '+s.sdWriteFailures);
    setText('sdWriteTiming',s.sdLastWriteMs+' / '+s.sdMaxWriteMs+' ms');
    setText('sdAverageWriteMs',s.sdAverageWriteMs+' ms');
    setText('sdReads',s.sdReadOperations+' / '+s.sdReadFailures);
    setText('sdReadTiming',s.sdLastReadMs+' / '+s.sdMaxReadMs+' ms');
    setText('httpRequests',s.httpRequests);
    setText('httpStatusRequests',s.httpStatusRequests);
    setText('httpClientErrorReports',s.httpClientErrorReports);
    setText('httpErrorResponses',s.httpErrorResponses);
    setText('httpLastRoute',s.httpLastRoute+' / '+s.httpLastStatusCode);
    setText('httpTiming',s.httpLastDurationUs+' us - '+s.httpLastRoute+' / '+s.httpLastStatusCode);
    setText('httpMaxTiming',s.httpMaxDurationUs+' us - '+s.httpMaxRoute+' / '+s.httpMaxStatusCode);
    setText('httpRootBuildTiming',s.httpRootLastBuildUs+' / '+s.httpRootMaxBuildUsSinceBoot+' us');
    setText('httpRootSendTiming',s.httpRootLastSendUs+' / '+s.httpRootMaxSendUsSinceBoot+' us');
    setText('httpRootBodyStatus',s.httpRootLastBodyBytes+' / '+s.httpRootMaxBodyBytesSinceBoot+' B / '+s.httpRootLastStatusCode);
    setText('httpRootHeaderWrite',s.httpRootLastHeaderAcceptedBytes+' / '+s.httpRootLastHeaderRequestedBytes+' B; '+s.httpRootLastHeaderWriteUs+' / '+s.httpRootMaxHeaderWriteUsSinceBoot+' us');
    setText('httpRootBodyWrite',s.httpRootLastBodyAcceptedBytes+' / '+s.httpRootLastBodyRequestedBytes+' B; '+s.httpRootLastBodyWriteUs+' / '+s.httpRootMaxBodyWriteUsSinceBoot+' us; '+s.httpRootLastWriteCalls+' writes');
    setText('loopTimingEvents',s.loopTimingEventCount);
    setText('loopCount',s.loopCount);
    setText('loopDuration',s.loopLastDurationUs+' / '+s.loopMaxDurationUs+' us');
    setText('loopGap',s.loopLastGapUs+' / '+s.loopMaxGapUs+' us');
    setText('eventCount',s.eventCount);
    setText('faultActiveCount',s.faultActiveCount);
    setText('ledState',s.ledState);
    setText('canState',s.canState);
    setText('canModeBitrate',(s.canTxMode==='LISTEN_ONLY'?'Listen-only':s.canTxMode)+' / '+(s.canBitrate/1000)+' kbit/s');
    setText('canInit',s.canInitAttempts+' / '+s.canInitFailures);
    setText('canRecovery',s.canBusOffCount+' / '+s.canRecoveryCount);
    setText('canRxTask',s.canRxTaskRunning?'RUNNING':(s.canRxTaskStarted?'STARTING':'NOT RUNNING'));
    setText('canFramesReceived',s.canFramesReceived);
    setText('canFrameTypes',s.canStandardFrames+' / '+s.canExtendedFrames+' / '+s.canRemoteFrames);
    setText('canHistory',s.canHistoryCount+' / '+s.canHistoryOverwrites);
    setText('canQueueDepth',s.canDriverRxQueueDepth+' / '+s.canDriverRxQueueMaxDepth);
    setText('canQueueFull',s.canRxQueueFullCount);
    setText('canDriverLoss',s.canDriverRxMissedCount+' / '+s.canDriverRxOverrunCount);
    setText('canErrorCounters',s.canDriverRxErrorCounter+' / '+s.canDriverTxErrorCounter);
    setText('canBusErrors',s.canDriverBusErrorCount+' / '+s.canDriverArbitrationLostCount);
    setText('canReceiveErrors',s.canReceiveErrors);
    setText('faultLogReady',s.faultLogReady?'READY':'NOT READY');
    setText('faultQueue',s.faultQueueCount+' / '+s.faultQueueDrops);
    setText('message','');
  }catch(e){
    setText('message','Status refresh failed: '+e.message);
    reportBrowserError('/api/status',e);
  }
}
async function refreshFaults(){
  try{
    const data=await fetchJson('/api/faults');
    const active=document.getElementById('activeFaults');
    if(!data.active.length){active.textContent='No active subsystem faults.';}
    else{active.textContent=data.active.map(f=>f.subsystem+' code '+f.code+': '+f.description).join('\n');active.style.whiteSpace='pre-wrap';}
    const history=document.getElementById('faultEvents');
    if(!data.events.length){history.textContent='No fault/recovery events retained.';}
    else{history.textContent=data.events.map(e=>e.timestampUs+' us  '+e.subsystem+' '+e.event+' ['+e.code+'] '+e.description).join('\n');history.style.whiteSpace='pre-wrap';}
    setText('faultActiveCount',data.activeCount);
    setText('ledState',data.ledState);
    setText('faultLogReady',data.logReady?'READY':'NOT READY');
    setText('faultQueue',data.queueCount+' / '+data.queueDrops);
  }catch(e){document.getElementById('faultEvents').textContent='Fault history unavailable: '+e.message;}
}
async function refreshEvents(){
  try{
    const data=await fetchJson('/api/events');
    const host=document.getElementById('events');
    if(!data.events.length){host.textContent='No events recorded.';return;}
    const table=document.createElement('table');
    const head=document.createElement('tr');
    ['Uptime','Severity','Event'].forEach(v=>{const th=document.createElement('th');th.textContent=v;head.appendChild(th);});
    table.appendChild(head);
    data.events.forEach(ev=>{
      const tr=document.createElement('tr');
      [ev.uptime,ev.severity,ev.message].forEach(v=>{const td=document.createElement('td');td.textContent=v;tr.appendChild(td);});
      table.appendChild(tr);
    });
    host.replaceChildren(table);
  }catch(e){document.getElementById('events').textContent='Event retrieval failed: '+e.message;reportBrowserError('/api/events',e);}
}
async function runTest(){
  setText('message','Running SD test...');
  try{
    const s=await fetchJson('/api/test');
    setText('message',s.sdTestResult);
    await refreshStatus();
    await refreshEvents();
  }catch(e){setText('message','SD test request failed: '+e.message);reportBrowserError('/api/test',e);}
}
async function refreshHttpErrors(){
  try{
    const data=await fetchJson('/api/http-errors');
    const host=document.getElementById('httpErrors');
    if(!data.errors.length){host.textContent='No HTTP error responses recorded.';return;}
    host.textContent=data.errors.map(e=>e.uptime+'  '+e.method+' '+e.uri+'  HTTP '+e.status).join('\n');
    host.style.whiteSpace='pre-wrap';
  }catch(e){document.getElementById('httpErrors').textContent='HTTP history unavailable: '+e.message;}
}
async function refreshLoopEvents(){
  try{
    const data=await fetchJson('/api/loop-events');
    const host=document.getElementById('loopEvents');
    if(!data.events.length){host.textContent='No loop timing events recorded.';return;}
    host.textContent=data.events.map(e=>e.uptime+'  gap '+e.gapUs+' us; duration '+e.durationUs+' us; HTTP '+e.httpRoute+' / '+e.httpStatus).join('\n');
    host.style.whiteSpace='pre-wrap';
  }catch(e){document.getElementById('loopEvents').textContent='Loop history unavailable: '+e.message;}
}
organizeDashboardPages();
showPage('overview');
refreshStatus();
refreshLogging();
setInterval(refreshStatus,5000);
// Logging state remains polled on every page because it gates SD file access.
setInterval(refreshLogging,5000);
// Other page-specific endpoints are polled only while their page is visible.
setInterval(refreshActivePage,5000);
</script>
</body>
</html>
)rawliteral";

static const char DASHBOARD_VERSION_TOKEN[] PROGMEM = "__FIRMWARE_VERSION__";

bool dashboardVersionTokenAt(size_t offset) {
  const size_t tokenLength = sizeof(DASHBOARD_VERSION_TOKEN) - 1;
  for (size_t i = 0; i < tokenLength; ++i) {
    if (pgm_read_byte(DASHBOARD_HTML + offset + i) != pgm_read_byte(DASHBOARD_VERSION_TOKEN + i)) return false;
  }
  return true;
}

size_t dashboardHtmlLength() {
  const size_t templateLength = sizeof(DASHBOARD_HTML) - 1;
  const size_t tokenLength = sizeof(DASHBOARD_VERSION_TOKEN) - 1;
  const size_t versionLength = strlen(FIRMWARE_VERSION);
  size_t tokens = 0;
  for (size_t i = 0; i + tokenLength <= templateLength; ++i) {
    if (dashboardVersionTokenAt(i)) { ++tokens; i += tokenLength - 1; }
  }
  return templateLength - (tokens * tokenLength) + (tokens * versionLength);
}

void sendDashboardHtml() {
  const size_t templateLength = sizeof(DASHBOARD_HTML) - 1;
  const size_t tokenLength = sizeof(DASHBOARD_VERSION_TOKEN) - 1;
  size_t position = 0;
  while (position < templateLength) {
    size_t match = position;
    while (match + tokenLength <= templateLength && !dashboardVersionTokenAt(match)) ++match;
    if (match + tokenLength > templateLength) {
      server.sendContent_P(DASHBOARD_HTML + position, templateLength - position);
      break;
    }
    if (match > position) server.sendContent_P(DASHBOARD_HTML + position, match - position);
    server.sendContent(String(FIRMWARE_VERSION));
    position = match + tokenLength;
  }
}

// -----------------------------------------------------------------------------
// Serial command interface
// -----------------------------------------------------------------------------

bool enqueueDeferredSerialCommand(const char *command) {
  if (serialDeferredCount >= SERIAL_DEFERRED_QUEUE_LENGTH) {
    serialDeferredRejected++;
    Serial.println(F("[SERIAL] Deferred-command queue full; command rejected."));
    return false;
  }
  snprintf(serialDeferredQueue[serialDeferredHead], sizeof(serialDeferredQueue[0]), "%s", command);
  serialDeferredHead = (serialDeferredHead + 1) % SERIAL_DEFERRED_QUEUE_LENGTH;
  serialDeferredCount++;
  serialDeferredAccepted++;
  printCommandEcho(command);
  Serial.print(F("[SERIAL] Command queued; waiting for "));
  Serial.print(webTransferActive ? webTransferName : "SD operation");
  Serial.println(F(" to release resources."));
  return true;
}

void serviceSerial() {
  const bool resourcesBusy = webTransferActive || sdOperationActive;
  if (!resourcesBusy && serialDeferredCount > 0) {
    char deferred[160];
    snprintf(deferred, sizeof(deferred), "%s", serialDeferredQueue[serialDeferredTail]);
    serialDeferredTail = (serialDeferredTail + 1) % SERIAL_DEFERRED_QUEUE_LENGTH;
    serialDeferredCount--;
    Serial.print(F("[SERIAL] Executing queued command: "));
    Serial.println(deferred);
    processSerialCommand(deferred);
    serialDeferredExecuted++;
  }

  while (Serial.available() > 0) {
    char c = (char)Serial.read();
    if (c == '\r') continue;

    if (c == '\n') {
      if (!serialCommandOverflow) {
        serialCommandBuffer[serialCommandLength] = '\0';
        if (serialCommandLength > 0) {
          if (webTransferActive || sdOperationActive) {
            enqueueDeferredSerialCommand(serialCommandBuffer);
          } else {
            printCommandEcho(serialCommandBuffer);
            processSerialCommand(serialCommandBuffer);
          }
        }
      } else {
        Serial.println(F("[SERIAL] Command too long; discarded."));
      }
      serialCommandLength = 0;
      serialCommandOverflow = false;
      continue;
    }

    if (!serialCommandOverflow) {
      if (serialCommandLength < sizeof(serialCommandBuffer) - 1) {
        serialCommandBuffer[serialCommandLength++] = c;
      } else {
        serialCommandOverflow = true;
      }
    }
  }
}

void printCommandEcho(const char *command) {
  Serial.print(F("> "));
  if (!strncmp(command, "wifi connect ", 13)) {
    const char *credentials = command + 13;
    const char *separator = strchr(credentials, '|');
    if (separator) {
      Serial.print(F("wifi connect "));
      for (const char *p = credentials; p < separator; ++p) Serial.write(*p);
      Serial.println(F("|[PASSWORD HIDDEN]"));
    } else {
      Serial.println(F("wifi connect [CREDENTIALS HIDDEN]"));
    }
  } else {
    Serial.println(command);
  }
}

void processSerialCommand(char *command) {
  if (!strcmp(command, "help")) {
    printHelp();
  } else if (!strcmp(command, "status")) {
    printStatus();
  } else if (!strcmp(command, "events")) {
    printEvents();
  } else if (!strcmp(command, "faults")) {
    printFaults();
  } else if (!strcmp(command, "faults clear")) {
    faultHistoryHead = 0;
    faultHistoryCount = 0;
    Serial.println(F("[FAULTS] RAM event history cleared. Active faults, queued SD records, and /diag/FAULTS.CSV preserved."));
  } else if (!strcmp(command, "httperrors")) {
    printHttpErrors();
  } else if (!strcmp(command, "loopevents")) {
    printLoopEvents();
  } else if (!strcmp(command, "checkpoints")) {
    printBootCheckpoints();
  } else if (!strcmp(command, "diag list") || !strcmp(command, "diag status")) {
    printDiagnosticTests();
  } else if (!strncmp(command, "diag run ", 9)) {
    startDiagnosticTest(command + 9);
  } else if (!strcmp(command, "diag confirm pass")) {
    if (diagnosticLedAwaitingConfirmation) completeLedDiagnostic(true);
    else Serial.println(F("[DIAG] No LED test is awaiting confirmation."));
  } else if (!strcmp(command, "diag confirm fail")) {
    if (diagnosticLedAwaitingConfirmation) completeLedDiagnostic(false);
    else Serial.println(F("[DIAG] No LED test is awaiting confirmation."));
  } else if (!strcmp(command, "diag capture")) {
    bool accepted = requestDiagnosticCapture("Manual serial request", false);
    Serial.println(accepted ? F("[DIAG] Snapshot queued.") : F("[DIAG] Snapshot not queued; check status/SD/cooldown."));
  } else if (!strcmp(command, "verbose status")) {
    printVerboseStatus();
  } else if (!strcmp(command, "verbose on")) {
    setVerboseLogging(true);
    printVerboseStatus();
  } else if (!strcmp(command, "verbose off")) {
    setVerboseLogging(false);
    printVerboseStatus();
  } else if (!strcmp(command, "verbose freeze")) {
    addEvent("INFO", "Verbose diagnostic buffer frozen");
    verboseLoggingFrozen = true;
    printVerboseStatus();
  } else if (!strcmp(command, "verbose resume")) {
    setVerboseLogging(true);
    printVerboseStatus();
  } else if (!strcmp(command, "verbose clear")) {
    clearVerboseRecords();
    printVerboseStatus();
  } else if (!strncmp(command, "verbose interval ", 17)) {
    uint32_t value = (uint32_t)strtoul(command + 17, nullptr, 10);
    if (value < DIAG_MIN_SAMPLE_INTERVAL_MS || value > DIAG_MAX_SAMPLE_INTERVAL_MS) {
      Serial.printf("[VERBOSE] Interval must be %lu-%lu ms.\n",
                    (unsigned long)DIAG_MIN_SAMPLE_INTERVAL_MS,
                    (unsigned long)DIAG_MAX_SAMPLE_INTERVAL_MS);
    } else {
      diagnosticSampleIntervalMs = value;
      diagnosticLastSampleMs = 0;
      if (diagnosticPreferences.begin("diagcfg", false)) {
        diagnosticPreferences.putUInt("diagMs", value);
        diagnosticPreferences.end();
      }
      printVerboseStatus();
    }
  } else if (!strcmp(command, "diag threshold") || !strcmp(command, "diag threshold status")) {
    Serial.printf("[DIAG] Loop timing threshold: %lu ms (range %lu-%lu).\n",
                  (unsigned long)loopDiagnosticThresholdMs,
                  (unsigned long)DIAG_MIN_LOOP_THRESHOLD_MS,
                  (unsigned long)DIAG_MAX_LOOP_THRESHOLD_MS);
  } else if (!strncmp(command, "diag threshold ", 15)) {
    uint32_t value = (uint32_t)strtoul(command + 15, nullptr, 10);
    if (value < DIAG_MIN_LOOP_THRESHOLD_MS || value > DIAG_MAX_LOOP_THRESHOLD_MS) {
      Serial.printf("[DIAG] Threshold must be %lu-%lu ms.\n",
                    (unsigned long)DIAG_MIN_LOOP_THRESHOLD_MS,
                    (unsigned long)DIAG_MAX_LOOP_THRESHOLD_MS);
    } else {
      loopDiagnosticThresholdMs = value;
      if (diagnosticPreferences.begin("diagcfg", false)) {
        diagnosticPreferences.putUInt("loopMs", value);
        diagnosticPreferences.end();
      }
      Serial.printf("[DIAG] Loop timing threshold set to %lu ms.\n", (unsigned long)value);
    }
  } else if (!strcmp(command, "log status")) {
    printCANLoggingStatus();
  } else if (!strcmp(command, "log size")) {
    Serial.printf("[CAN LOG] File rotation limit: %lu MiB (valid range %u-%u MiB).\n", (unsigned long)(canLogMaxFileSizeBytes / (1024UL * 1024UL)), CAN_LOG_MIN_FILE_SIZE_MIB, CAN_LOG_MAX_FILE_SIZE_MIB);
  } else if (!strncmp(command, "log size ", 9)) {
    uint32_t mib = (uint32_t)strtoul(command + 9, nullptr, 10);
    if (!setCANLogFileSizeMiB(mib, true)) {
      Serial.printf("[CAN LOG] Cannot set size. Use %u-%u MiB and stop capture first.\n", CAN_LOG_MIN_FILE_SIZE_MIB, CAN_LOG_MAX_FILE_SIZE_MIB);
    } else {
      Serial.printf("[CAN LOG] File rotation limit saved: %lu MiB. Applies to next capture.\n", (unsigned long)mib);
    }
  } else if (!strcmp(command, "log start")) {
    startCANLogging();
  } else if (!strcmp(command, "log stop")) {
    stopCANLogging(true);
  } else if (!strcmp(command, "can")) {
    printCANFrames(16);
  } else if (!strncmp(command, "can frames", 10) && (command[10] == '\0' || command[10] == ' ')) {
    char *countText = command + 10;
    while (*countText == ' ') countText++;
    uint8_t count = *countText ? (uint8_t)constrain(atoi(countText), 1, CAN_FRAME_HISTORY_SIZE) : 16;
    printCANFrames(count);
  } else if (!strcmp(command, "sdtest")) {
    runSDTest();
  } else if (!strcmp(command, "sd remount")) {
    remountSDCard();
  } else if (!strcmp(command, "reset")) {
    requestSoftwareReset("serial command");
  } else if (!strncmp(command, "ls", 2) && (command[2] == '\0' || command[2] == ' ')) {
    char *path = command + 2;
    while (*path == ' ') path++;
    printSDDirectory(*path ? path : "/diag");
  } else if (!strncmp(command, "cat ", 4)) {
    printSDFile(command + 4, "cat", 0);
  } else if (!strncmp(command, "head ", 5)) {
    char *path = command + 5;
    char *space = strrchr(path, ' ');
    uint16_t lines = 10;
    if (space) { *space = '\0'; lines = (uint16_t)constrain(atoi(space + 1), 1, 200); }
    printSDFile(path, "head", lines);
  } else if (!strncmp(command, "tail ", 5)) {
    char *path = command + 5;
    char *space = strrchr(path, ' ');
    uint16_t lines = 10;
    if (space) { *space = '\0'; lines = (uint16_t)constrain(atoi(space + 1), 1, 50); }
    printSDFile(path, "tail", lines);
  } else if (!strcmp(command, "web status")) {
    printWebStatus();
  } else if (!strcmp(command, "web restart")) {
    restartWebServer();
  } else if (!strcmp(command, "mdns status")) {
    printMDNSStatus();
  } else if (!strcmp(command, "mdns restart")) {
    restartMDNS("manual serial command");
    printMDNSStatus();
  } else if (!strcmp(command, "wifi status")) {
    printWiFiStatus();
  } else if (!strcmp(command, "wifi connect")) {
    if (configuredStaSsid.length() == 0) {
      Serial.println(F("[Wi-Fi] No saved infrastructure credentials. Use wifi connect SSID|PASSWORD first."));
      return;
    }
    Serial.print(F("[Wi-Fi] Reconnecting using saved credentials for SSID: "));
    Serial.println(configuredStaSsid);
    startStationConnection(configuredStaSsid, configuredStaPassword, false);
  } else if (!strcmp(command, "wifi scan")) {
    startWiFiScan();
  } else if (!strcmp(command, "wifi disconnect")) {
    WiFi.disconnect(false, false);
    wifiStaManuallyDisconnected = true;
    wifiStaConnecting = false;
    wifiStaConnected = false;
    wifiStaWasConnected = false;
    nextStaRetryMs = 0;
    clearFault(FAULT_WIFI_STA, "Infrastructure Wi-Fi manually disconnected by user");
    addEvent("INFO", "Infrastructure Wi-Fi manually disconnected");
    Serial.println(F("[Wi-Fi] Disconnected. Saved credentials retained."));
  } else if (!strcmp(command, "wifi forget")) {
    WiFi.disconnect(false, false);
    wifiStaManuallyDisconnected = true;
    wifiStaConnecting = false;
    wifiStaConnected = false;
    wifiStaWasConnected = false;
    configuredStaSsid = "";
    configuredStaPassword = "";
    clearFault(FAULT_WIFI_STA, "Infrastructure Wi-Fi credentials removed by user");
    if (preferencesReady) {
      preferences.remove("ssid");
      preferences.remove("pass");
    }
    addEvent("INFO", "Saved infrastructure credentials erased");
    Serial.println(F("[Wi-Fi] Saved credentials erased."));
  } else if (!strncmp(command, "wifi connect ", 13)) {
    char *credentials = command + 13;
    char *separator = strchr(credentials, '|');

    if (!separator) {
      Serial.println(F("Syntax: wifi connect SSID|PASSWORD"));
      return;
    }

    *separator = '\0';
    String ssid(credentials);
    String password(separator + 1);
    startStationConnection(ssid, password, true);
  } else {
    Serial.println(F("Unknown command."));
    printHelp();
  }
}

void printHelp() {
  Serial.println();
  Serial.println(F("SD-CANbus-Logger SERIAL COMMANDS"));
  Serial.println(F("--------------------------------"));
  Serial.println(F("help                         Show commands"));
  Serial.println(F("status                       Full system status"));
  Serial.println(F("events                       Recent diagnostic event history"));
  Serial.println(F("faults                       Active faults and recent fault/recovery events"));
  Serial.println(F("faults clear                 Clear RAM history; preserve active/pending/persistent faults"));
  Serial.println(F("httperrors                   Recent HTTP 4xx/5xx requests"));
  Serial.println(F("loopevents                   Recent loop timing anomalies (configured threshold)"));
  Serial.println(F("checkpoints                  Boot memory checkpoints"));
  Serial.println(F("diag list/status              List hardware diagnostic tests and results"));
  Serial.println(F("diag run <test>               Run led, sd, can, or wifi test"));
  Serial.println(F("diag confirm pass|fail        Confirm the LED visual test result"));
  Serial.println(F("verbose status               Verbose recorder status"));
  Serial.println(F("verbose on/off               Enable/disable RAM diagnostic recording"));
  Serial.println(F("verbose freeze/resume        Freeze/resume the RAM record buffer"));
  Serial.println(F("verbose clear                Clear retained RAM records"));
  Serial.println(F("verbose interval <ms>        Set sample interval (250-10000 ms)"));
  Serial.println(F("diag capture                 Save recent diagnostic snapshot to SD"));
  Serial.println(F("diag threshold [ms]          Show/set loop event threshold (10-1000 ms)"));
  Serial.println(F("can                          Show the 16 most recent CAN frames"));
  Serial.println(F("can frames [count]           Show 1-32 recent CAN frames"));
  Serial.println(F("log start                    Start a new binary CAN capture"));
  Serial.println(F("log stop                     Stop, drain, and close capture"));
  Serial.println(F("log status                   Show CAN logging counters"));
  Serial.println(F("log size                     Show per-file rotation limit"));
  Serial.println(F("log size <MiB>               Set/persist per-file limit (1-64 MiB; stopped only)"));
  Serial.println(F("sdtest                       Run SD write/append/readback test"));
  Serial.println(F("sd remount                    Unmount, remount, and verify the SD card"));
  Serial.println(F("reset                        Finalize active capture, then restart"));
  Serial.println(F("ls [path]                    List /diag files (default /diag)"));
  Serial.println(F("cat <path>                   Display complete diagnostic file"));
  Serial.println(F("head <path> [lines]          Display first N lines (default 10)"));
  Serial.println(F("tail <path> [lines]          Display last N lines (default 10)"));
  Serial.println(F("wifi status                  Show AP and infrastructure status"));
  Serial.println(F("web status                   Show HTTP server and transfer status"));
  Serial.println(F("web restart                  Restart HTTP server only"));
  Serial.println(F("mdns status                  Show mDNS state and lifecycle counters"));
  Serial.println(F("mdns restart                 Restart mDNS without rebooting"));
  Serial.println(F("wifi connect                  Reconnect using saved credentials"));
  Serial.println(F("wifi connect SSID|PASSWORD   Save credentials and connect"));
  Serial.println(F("wifi scan                     Scan nearby networks (asynchronous)"));
  Serial.println(F("wifi disconnect              Disconnect; retain saved credentials"));
  Serial.println(F("wifi forget                  Erase saved infrastructure credentials"));
  Serial.println();
  Serial.println(F("SD file inspection is read-only and restricted to /diag."));
  Serial.println(F("CAN/TWAI is fixed at 250 kbit/s, listen-only; binary CAN capture is stored under /diag."));
  Serial.println(F("Verbose diagnostics are RAM-only; enable with 'verbose on'. Diagnostic snapshots are saved under /diag/DIAG_*.CSV."));
  Serial.println(F("AP remains enabled as a recovery interface."));
  Serial.println(F("Wi-Fi password is never printed."));
  Serial.println();
}

void printStatus() {
  uint32_t freeHeap = ESP.getFreeHeap();
  uint32_t largestBlock = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
  uint32_t internalFree = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  float fragmentation = freeHeap ? 100.0f * (1.0f - ((float)largestBlock / (float)freeHeap)) : 0.0f;

  Serial.println();
  Serial.println(F("SD-CANbus-Logger SYSTEM STATUS"));
  Serial.println(F("=============================="));
  Serial.print(F("Project:              ")); Serial.println(PROJECT_NAME);
  Serial.print(F("Firmware:             ")); Serial.println(FIRMWARE_VERSION);
  Serial.print(F("Build:                ")); Serial.println(BUILD_LABEL);
  Serial.print(F("Arduino core:         ")); Serial.println(systemInfo.arduinoCoreVersion);
  Serial.print(F("ESP-IDF:              ")); Serial.println(systemInfo.espIdfVersion);
  Serial.print(F("Chip:                 ")); Serial.println(systemInfo.chipModel);
  Serial.print(F("Chip revision:        ")); Serial.println(systemInfo.chipRevision);
  Serial.print(F("CPU frequency:        ")); Serial.print(systemInfo.cpuMHz); Serial.println(F(" MHz"));
  Serial.print(F("Flash capacity:       ")); Serial.print((double)systemInfo.flashChipSize / 1048576.0, 1); Serial.println(F(" MB"));
  Serial.print(F("Sketch size:          ")); Serial.print((double)systemInfo.sketchSize / 1024.0, 1); Serial.println(F(" KB"));
  Serial.print(F("Free app space:       ")); Serial.print((double)systemInfo.freeSketchSpace / 1024.0, 1); Serial.println(F(" KB"));
  Serial.print(F("Uptime:               ")); Serial.println(formatUptime(millis() - bootMillis));
  Serial.print(F("Reset reason:         ")); Serial.println(systemInfo.resetReason);
  Serial.print(F("System health:        ")); Serial.println(getSystemHealth());
  printSystemHealthDetails();

  Serial.println();
  Serial.println(F("MEMORY"));
  Serial.println(F("------"));
  Serial.print(F("Free heap:            ")); Serial.print(freeHeap); Serial.println(F(" bytes"));
  Serial.print(F("Minimum free heap:    ")); Serial.print(ESP.getMinFreeHeap()); Serial.println(F(" bytes"));
  Serial.print(F("Largest free block:   ")); Serial.print(largestBlock); Serial.println(F(" bytes"));
  Serial.print(F("Internal free heap:   ")); Serial.print(internalFree); Serial.println(F(" bytes"));
  Serial.print(F("Fragmentation index:  ")); Serial.print(fragmentation, 1); Serial.println(F("%"));

  printWiFiStatus();

  Serial.println(F("SD STORAGE"));
  Serial.println(F("-----------"));
  Serial.print(F("Mounted:              ")); Serial.println(sdReady ? F("YES") : F("NO"));
  Serial.print(F("Card type:            ")); Serial.println(sdCardTypeText);
  Serial.print(F("Card capacity:        ")); Serial.print((double)sdCardCapacityBytes / 1048576.0, 1); Serial.println(F(" MB"));
  Serial.print(F("Filesystem total:     ")); Serial.print((double)sdTotalBytes / 1048576.0, 1); Serial.println(F(" MB"));
  Serial.print(F("Filesystem used:      ")); Serial.print((double)sdUsedBytes / 1048576.0, 1); Serial.println(F(" MB"));
  Serial.print(F("Filesystem free:      ")); Serial.print((double)(sdTotalBytes - sdUsedBytes) / 1048576.0, 1); Serial.println(F(" MB"));
  Serial.print(F("Mount attempts/fails: ")); Serial.print(sdMountAttempts); Serial.print(F(" / ")); Serial.println(sdMountFailures);
  Serial.print(F("SD tests:             ")); Serial.println(sdTestCount);
  Serial.print(F("Last test:            ")); Serial.println(sdLastResult);
  Serial.print(F("Test duration:        ")); Serial.print(sdTestDurationMs); Serial.println(F(" ms"));
  Serial.print(F("Write ops/failures:   ")); Serial.print(sdWriteOperations); Serial.print(F(" / ")); Serial.println(sdWriteFailures);
  Serial.print(F("Last/max write:       ")); Serial.print(sdLastWriteDurationMs); Serial.print(F(" / ")); Serial.print(sdMaxWriteDurationMs); Serial.println(F(" ms"));
  Serial.print(F("Average write:        ")); Serial.print(sdWriteOperations ? (double)sdTotalWriteDurationMs / sdWriteOperations : 0.0, 2); Serial.println(F(" ms"));
  Serial.print(F("Read ops/failures:    ")); Serial.print(sdReadOperations); Serial.print(F(" / ")); Serial.println(sdReadFailures);
  Serial.print(F("Last/max read:        ")); Serial.print(sdLastReadDurationMs); Serial.print(F(" / ")); Serial.print(sdMaxReadDurationMs); Serial.println(F(" ms"));

  Serial.println();
  Serial.println(F("HTTP SERVER"));
  Serial.println(F("-----------"));
  Serial.print(F("Total requests:       ")); Serial.println(httpRequests);
  Serial.print(F("Status requests:      ")); Serial.println(httpStatusRequests);
  Serial.print(F("Test requests:        ")); Serial.println(httpTestRequests);
  Serial.print(F("Browser error reports:")); Serial.print(F(" ")); Serial.println(httpClientErrorReports);
  Serial.print(F("HTTP error responses: ")); Serial.println(httpErrorResponses);
  Serial.print(F("404 requests:         ")); Serial.println(httpNotFoundRequests);
  Serial.print(F("Last route:           ")); Serial.println(httpLastRoute);
  Serial.print(F("Last status:          ")); Serial.println(httpLastStatusCode);
  Serial.print(F("Last handler:         ")); Serial.print(httpLastDurationUs); Serial.print(F(" us - ")); Serial.print(httpLastRoute); Serial.print(F(" / ")); Serial.println(httpLastStatusCode);
  Serial.print(F("Max handler:          ")); Serial.print(httpMaxDurationUs); Serial.print(F(" us - ")); Serial.print(httpMaxRoute); Serial.print(F(" / ")); Serial.println(httpMaxStatusCode);
  Serial.print(F("Root header write:    ")); Serial.print(httpRootLastHeaderAcceptedBytes); Serial.print('/'); Serial.print(httpRootLastHeaderRequestedBytes); Serial.print(F(" bytes in ")); Serial.print(httpRootLastHeaderWriteUs); Serial.print(F(" us; max ")); Serial.println(httpRootMaxHeaderWriteUs);
  Serial.print(F("Root body write:      ")); Serial.print(httpRootLastBodyAcceptedBytes); Serial.print('/'); Serial.print(httpRootLastBodyRequestedBytes); Serial.print(F(" bytes in ")); Serial.print(httpRootLastBodyWriteUs); Serial.print(F(" us; max ")); Serial.println(httpRootMaxBodyWriteUs);
  Serial.print(F("Root write calls:     ")); Serial.println(httpRootLastWriteCalls);
  Serial.print(F("HTTP error history:   ")); Serial.print(httpErrorCount); Serial.print(F(" retained; ")); Serial.println(httpErrorResponses);
  Serial.print(F("HTTP server state:    ")); Serial.println(webServerStarted ? F("RUNNING") : F("STOPPED"));
  Serial.print(F("Transfer active/time: ")); Serial.print(webTransferActive ? F("YES") : F("NO")); Serial.print(F(" / ")); Serial.print(webTransferLastDurationMs); Serial.println(F(" ms"));
  Serial.print(F("Deferred serial cmds: ")); Serial.print(serialDeferredCount); Serial.print(F(" queued; ")); Serial.print(serialDeferredAccepted); Serial.print(F(" accepted; ")); Serial.println(serialDeferredRejected);

  Serial.println();
  Serial.println(F("MAIN LOOP"));
  Serial.println(F("---------"));
  Serial.print(F("Loop iterations:      ")); Serial.println(loopCount);
  Serial.print(F("Last/max duration:    ")); Serial.print(loopLastDurationUs); Serial.print(F(" / ")); Serial.print(loopMaxDurationUs); Serial.println(F(" us"));
  Serial.print(F("Last/max loop gap:    ")); Serial.print(loopLastGapUs); Serial.print(F(" / ")); Serial.print(loopMaxGapUs); Serial.println(F(" us"));
  Serial.print(F("Loop timing events:   ")); Serial.print(loopTimingEventCount); Serial.print(F(" total; ")); Serial.print(loopEventCount); Serial.println(F(" retained"));

  Serial.println();
  Serial.print(F("Diagnostic events:    ")); Serial.println(eventCount);
  Serial.print(F("Boot checkpoints:     ")); Serial.println(bootCheckpointCount);
  Serial.print(F("Active faults:        ")); Serial.println(getActiveFaultCount());
  for (uint8_t i = 0; i < FAULT_ID_COUNT; i++) {
    if (activeFaults[i].active) {
      Serial.print(F("  ")); Serial.print(activeFaults[i].subsystem);
      Serial.print(F(": ")); Serial.println(activeFaults[i].description);
    }
  }
  Serial.print(F("Fault event queue:    ")); Serial.print(faultQueueCount); Serial.print(F(" queued; ")); Serial.print(faultQueueDropCount); Serial.println(F(" dropped"));
  Serial.print(F("Fault file:           "));
  if (faultLogReady) Serial.println(FAULT_LOG_FILE);
  else Serial.println(F("NOT READY"));
  Serial.print(F("Fault file writes:    ")); Serial.print(faultLogWriteCount); Serial.print(F(" pass; ")); Serial.println(faultLogWriteFailures);
  Serial.print(F("File list/read/download requests: ")); Serial.print(sdFileListRequests); Serial.print(F(" / ")); Serial.print(sdFileReadRequests); Serial.print(F(" / ")); Serial.println(sdFileDownloadRequests);
  Serial.print(F("File operation failures: ")); Serial.println(sdFileOperationFailures);
  if (faultHistoryCount) {
    uint8_t lastIndex = (faultHistoryHead + FAULT_HISTORY_SIZE - 1) % FAULT_HISTORY_SIZE;
    const FaultEventRecord &lastFaultEvent = faultEventHistory[lastIndex];
    Serial.print(F("Last fault event:     "));
    Serial.print(lastFaultEvent.subsystem); Serial.print(' ');
    Serial.print(lastFaultEvent.event); Serial.print(F(" - "));
    Serial.println(lastFaultEvent.description);
  } else {
    Serial.println(F("Last fault event:     None retained"));
  }
  Serial.print(F("Diagnostic LED:       ")); Serial.print(getLedPatternText()); Serial.print(F(" on GPIO")); Serial.println(RGB_LED_DATA_PIN);
  Serial.println(F("CAN / TWAI"));
  Serial.println(F("----------"));
  Serial.print(F("State:                ")); Serial.println(canStateText);
  Serial.print(F("Mode / bitrate:       LISTEN-ONLY / ")); Serial.println(canCurrentBitrate);
  Serial.print(F("RX / TX pins:         ")); Serial.print(CAN_RX_PIN); Serial.print(F(" / ")); Serial.println(CAN_TX_PIN);
  Serial.print(F("Init attempts/fails:  ")); Serial.print(canInitAttempts); Serial.print(F(" / ")); Serial.println(canInitFailures);
  bool rxTaskRunningSnapshot;
  uint32_t framesReceivedSnapshot, standardFramesSnapshot, extendedFramesSnapshot;
  uint32_t remoteFramesSnapshot, historyCountSnapshot, historyOverwritesSnapshot;
  uint32_t queueDepthSnapshot, queueMaxDepthSnapshot, queueFullSnapshot;
  uint32_t missedSnapshot, overrunSnapshot, rxErrCounterSnapshot, txErrCounterSnapshot;
  uint32_t busErrorSnapshot, arbLostSnapshot, txFailedSnapshot, receiveErrorsSnapshot, lastErrorSnapshot;
  uint64_t lastFrameTimestampSnapshot;
  portENTER_CRITICAL(&canMux);
  rxTaskRunningSnapshot = canRxTaskRunning;
  framesReceivedSnapshot = canFramesReceived;
  standardFramesSnapshot = canStandardFrames;
  extendedFramesSnapshot = canExtendedFrames;
  remoteFramesSnapshot = canRemoteFrames;
  historyCountSnapshot = canFrameHistoryCount;
  historyOverwritesSnapshot = canHistoryOverwrites;
  queueDepthSnapshot = canDriverRxQueueDepth;
  queueMaxDepthSnapshot = canDriverRxQueueMaxDepth;
  queueFullSnapshot = canRxQueueFullCount;
  missedSnapshot = canDriverRxMissedCount;
  overrunSnapshot = canDriverRxOverrunCount;
  rxErrCounterSnapshot = canDriverRxErrorCounter;
  txErrCounterSnapshot = canDriverTxErrorCounter;
  busErrorSnapshot = canDriverBusErrorCount;
  arbLostSnapshot = canDriverArbitrationLostCount;
  txFailedSnapshot = canDriverTxFailedCount;
  receiveErrorsSnapshot = canReceiveErrors;
  lastFrameTimestampSnapshot = canLastFrameTimestampUs;
  lastErrorSnapshot = canLastError;
  portEXIT_CRITICAL(&canMux);
  Serial.print(F("Receive task:         ")); Serial.println(rxTaskRunningSnapshot ? F("RUNNING") : (canRxTaskStarted ? F("STARTING") : F("NOT RUNNING")));
  Serial.print(F("Bus-off/recoveries:   ")); Serial.print(canBusOffCount); Serial.print(F(" / ")); Serial.println(canRecoveryCount);
  Serial.print(F("Frames received:      ")); Serial.println(framesReceivedSnapshot);
  Serial.print(F("Standard/extended:    ")); Serial.print(standardFramesSnapshot); Serial.print(F(" / ")); Serial.println(extendedFramesSnapshot);
  Serial.print(F("Remote frames:        ")); Serial.println(remoteFramesSnapshot);
  Serial.print(F("History retained:     ")); Serial.print(historyCountSnapshot); Serial.print(F(" / overwritten: ")); Serial.println(historyOverwritesSnapshot);
  Serial.print(F("RX queue current/max: ")); Serial.print(queueDepthSnapshot); Serial.print(F(" / ")); Serial.println(queueMaxDepthSnapshot);
  Serial.print(F("RX queue full alerts: ")); Serial.println(queueFullSnapshot);
  Serial.print(F("Driver missed/overrun: ")); Serial.print(missedSnapshot); Serial.print(F(" / ")); Serial.println(overrunSnapshot);
  Serial.print(F("RX/TX error counters: ")); Serial.print(rxErrCounterSnapshot); Serial.print(F(" / ")); Serial.println(txErrCounterSnapshot);
  Serial.print(F("Bus errors/arb lost:  ")); Serial.print(busErrorSnapshot); Serial.print(F(" / ")); Serial.println(arbLostSnapshot);
  Serial.print(F("TX failed count:      ")); Serial.println(txFailedSnapshot);
  Serial.print(F("Receive API errors:   ")); Serial.println(receiveErrorsSnapshot);
  Serial.print(F("Last frame timestamp: ")); Serial.print((unsigned long long)lastFrameTimestampSnapshot); Serial.println(F(" us since boot"));
  Serial.print(F("Recovery attempts:    ")); Serial.println(canRecoveryAttempts);
  Serial.print(F("Last TWAI error:      0x")); Serial.println(lastErrorSnapshot, HEX);
  printCANLoggingStatus();
  Serial.println();
}
