#!/usr/bin/env python3
"""Capture an ESP8266 serial log while redacting HomeKit setup credentials."""

import argparse
import re
import sys
from pathlib import Path

import serial


PASSWORD_LINE_PATTERNS = (
    re.compile(r"(Using (?:user-specified|random) password:\s*).*$", re.IGNORECASE),
    re.compile(r"((?:setup(?:\s+code)?|password|passcode)\s*[:=]\s*).*$", re.IGNORECASE),
)
SETUP_CODE_PATTERN = re.compile(r"(?<!\d)\d{3}-\d{2}-\d{3}(?!\d)")


def redact(line: str) -> str:
    for pattern in PASSWORD_LINE_PATTERNS:
        line = pattern.sub(r"\1[REDACTED]", line)
    return SETUP_CODE_PATTERN.sub("[REDACTED_SETUP_CODE]", line)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", default="COM3", help="serial port (default: COM3)")
    parser.add_argument("--baud", type=int, default=115200, help="baud rate (default: 115200)")
    parser.add_argument("--output", required=True, type=Path, help="log file to create")
    parser.add_argument("--append", action="store_true", help="append instead of replacing the log")
    args = parser.parse_args()

    try:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        with serial.Serial(args.port, baudrate=args.baud, timeout=1) as port:
            with args.output.open("a" if args.append else "w", encoding="utf-8", newline="") as log:
                if hasattr(sys.stdout, "reconfigure"):
                    sys.stdout.reconfigure(errors="replace")
                print(
                    f"Serial capture started: {args.port} @ {args.baud}; sensitive setup-code lines are redacted.",
                    flush=True,
                )
                try:
                    while True:
                        raw = port.readline()
                        if not raw:
                            continue
                        line = raw.decode("utf-8", errors="replace").rstrip("\r\n")
                        line = redact(line)
                        log.write(line + "\n")
                        log.flush()
                        print(line, flush=True)
                except KeyboardInterrupt:
                    print("Serial capture stopped.", flush=True)
    except serial.SerialException as exc:
        print(f"Serial capture failed on {args.port}: {exc}", file=sys.stderr)
        return 2
    except OSError as exc:
        print(f"Cannot write serial log {args.output}: {exc}", file=sys.stderr)
        return 2

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
