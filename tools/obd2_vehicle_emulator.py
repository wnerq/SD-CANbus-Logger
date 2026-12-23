
#!/usr/bin/env python3
"""Emulate a basic OBD-II vehicle ECU over classic 11-bit CAN.

Uses python-can's Vector backend, which requires Windows and the Vector XL
Driver. Defaults match the logger's OBD auto-detection: 500 kbit/s first,
then 250 kbit/s. Connect the VN1610 and logger to the same properly terminated
CAN bus before running.

Install:  py -m pip install python-can
Run:      py tools/obd2_vehicle_emulator.py --channel 0 --bitrate 500000
"""

from __future__ import annotations

import argparse
import logging
import sys

import can


REQUEST_ID = 0x7DF  # OBD-II functional request
RESPONSE_ID = 0x7E8  # First ECU response ID; tester FC is 0x7E0

# Positive Mode 01 responses. Values are representative, deterministic
# readings. These cover every PID requested by the logger's initial scan.
PID_DATA: dict[int, bytes] = {
    0x01: bytes((0x00, 0x00, 0x00, 0x00)),  # monitor status
    0x03: bytes((0x01, 0x01)),              # fuel system 1/2: open loop
    0x04: bytes((0x40,)),                   # calculated load: 25.1%
    0x05: bytes((0x5A,)),                   # coolant: 50 C
    0x06: bytes((0x80,)),                   # short trim B1: 0%
    0x07: bytes((0x80,)),                   # long trim B1: 0%
    0x08: bytes((0x80,)),                   # short trim B2: 0%
    0x09: bytes((0x80,)),                   # long trim B2: 0%
    0x0A: bytes((0x20,)),                   # fuel pressure: 64 kPa
    0x0B: bytes((0x32,)),                   # intake MAP: 50 kPa
    0x0C: bytes((0x0A, 0x00)),              # engine speed: 640 RPM
    0x0D: bytes((0x00,)),                   # vehicle speed: 0 km/h
    0x0E: bytes((0x80,)),                   # timing advance: 0 degrees
    0x0F: bytes((0x46,)),                   # intake air: 20 C
    0x10: bytes((0x01, 0xF4)),              # MAF: 50.0 g/s
    0x11: bytes((0x20,)),                   # throttle: 12.5%
    0x1F: bytes((0x00, 0x3C)),              # run time: 60 s
    0x21: bytes((0x00, 0x00)),              # distance with MIL: 0 km
    0x2F: bytes((0x80,)),                   # fuel level: 50.2%
    0x33: bytes((0x65,)),                   # barometric pressure: 101 kPa
    0x42: bytes((0x2E, 0xE0)),              # control module voltage: 12.000 V
    0x46: bytes((0x46,)),                   # ambient air: 20 C
    0x49: bytes((0x20,)),                   # accelerator pedal: 12.5%
    0x4C: bytes((0x20,)),                   # commanded throttle: 12.5%
    0x5C: bytes((0x64,)),                   # engine oil: 60 C
}

# Example codes make Modes 03/07/0A exercise decoding and display.
DTC_RESPONSES: dict[int, bytes] = {
    0x03: bytes((0x01, 0x33, 0x03, 0x01)),  # current: P0133, P0301
    0x07: bytes((0x00, 0x00)),              # pending: none
    0x0A: bytes((0x00, 0x00)),              # permanent: none
}


def supported_bitmap(base: int) -> bytes:
    """Return the four-byte Mode 01 support bitmap for base PID 00/20/..."""
    mask = 0
    for pid in PID_DATA:
        if base < pid <= base + 0x20:
            mask |= 1 << (32 - (pid - base))
    if any(pid > base + 0x20 for pid in PID_DATA):
        mask |= 1  # Bit 0 advertises the next supported-PID bitmap.
    return mask.to_bytes(4, "big")


def mode01_payload(pid: int) -> bytes | None:
    if pid in (0x00, 0x20, 0x40, 0x60, 0x80, 0xA0, 0xC0):
        return supported_bitmap(pid)
    return PID_DATA.get(pid)


def single_frame(payload: bytes) -> bytes:
    """Encode an ISO-TP single frame (OBD payload max: seven bytes)."""
    if not 1 <= len(payload) <= 7:
        raise ValueError(f"Single-frame payload length must be 1..7, got {len(payload)}")
    return bytes((len(payload),)) + payload + bytes(7 - len(payload))


def decode_request(data: bytes) -> tuple[int, int | None] | None:
    """Accept ISO-TP single-frame OBD requests for Mode 01/03/07/0A."""
    if len(data) < 3 or data[0] >> 4 != 0:
        return None
    length = data[0] & 0x0F
    if length < 1 or length > len(data) - 1:
        return None
    service = data[1]
    if service == 0x01 and length >= 2:
        return service, data[2]
    if service in DTC_RESPONSES:
        return service, None
    return None


def respond(bus: can.BusABC, request: can.Message, noisy: bool = False) -> bool:
    decoded = decode_request(bytes(request.data))
    if decoded is None:
        if noisy:
            logging.info("Ignoring unsupported/malformed request: %s", request)
        return False

    service, pid = decoded
    if service == 0x01:
        assert pid is not None
        data = mode01_payload(pid)
        if data is None:
            if noisy:
                logging.info("PID 01 %02X is unsupported; no response", pid)
            return False
        payload = bytes((0x41, pid)) + data
        label = f"Mode 01 PID {pid:02X}"
    else:
        payload = bytes((service + 0x40,)) + DTC_RESPONSES[service]
        label = f"Mode {service:02X} DTC query"

    response = can.Message(
        arbitration_id=RESPONSE_ID,
        is_extended_id=False,
        is_fd=False,
        data=single_frame(payload),
    )
    bus.send(response, timeout=0.5)
    logging.info("%s: %s -> %s", label, request.data.hex(" "), response.data.hex(" "))
    return True


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--channel", type=int, default=0,
                        help="zero-based Vector CAN channel (default: 0)")
    parser.add_argument("--serial", type=int, default=None,
                        help="Vector interface serial number (optional; disambiguates devices)")
    parser.add_argument("--app-name", default="CANalyzer",
                        help="Vector XL application name configured in Vector Hardware Config")
    parser.add_argument("--bitrate", type=int, choices=(250000, 500000), default=500000,
                        help="CAN bitrate; logger autodetects 500k then 250k (default: 500000)")
    parser.add_argument("--quiet-unsupported", action="store_true",
                        help="do not print requests for unsupported PIDs")
    return parser.parse_args()


def main() -> int:
    args = parse_args()
    logging.basicConfig(level=logging.INFO, format="%(asctime)s %(message)s", datefmt="%H:%M:%S")
    try:
        bus = can.Bus(
            interface="vector",
            channel=args.channel,
            serial=args.serial,
            app_name=args.app_name,
            bitrate=args.bitrate,
            fd=False,
            listen_only=False,
            can_filters=[{"can_id": REQUEST_ID, "can_mask": 0x7FF, "extended": False},
                         {"can_id": 0x7E0, "can_mask": 0x7F8, "extended": False}],
        )
    except (can.CanError, OSError) as exc:
        logging.error("Could not open Vector CAN channel: %s", exc)
        logging.error("Check VN1610/XL Driver, channel, application mapping, and bitrate.")
        return 2

    logging.info("OBD-II emulator active: Vector channel %s, %d bit/s; request ID 7DF, ECU ID 7E8",
                 args.channel, args.bitrate)
    logging.info("Connect the logger CAN transceiver and VN1610 to the same bus with termination.")
    logging.info("Press Ctrl+C to stop.")
    try:
        while True:
            message = bus.recv(timeout=0.25)
            if message is None or message.is_error_frame or message.is_remote_frame:
                continue
            if message.is_extended_id or message.arbitration_id not in (REQUEST_ID, 0x7E0):
                continue
            respond(bus, message, noisy=not args.quiet_unsupported)
    except KeyboardInterrupt:
        logging.info("Stopping emulator.")
    except can.CanError as exc:
        logging.error("Vector CAN error: %s", exc)
        return 1
    finally:
        bus.shutdown()
    return 0


if __name__ == "__main__":
    sys.exit(main())
