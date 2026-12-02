"""Receive Smart Parking telemetry from ESP32 over local Wi-Fi and append CSV rows.

Run with: python data_logger_wifi.py
The ESP32 sends HTTP POST requests to http://<laptop-ip>:5000/log.
"""

from __future__ import annotations

import csv
import json
from datetime import datetime
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from threading import Lock

HOST = "0.0.0.0"  # Listen on the laptop's network interfaces.
PORT = 5000
CSV_PATH = Path(__file__).resolve().parent / "parking_data.csv"

FIELDNAMES = [
    "Timestamp",
    "Gate_A",
    "Gate_B",
    "Slot_1",
    "Slot_2",
    "Slot_3",
    "Slot_4",
    "Occupied",
    "Available",
]

CSV_LOCK = Lock()


def normalize_binary(value: object, field_name: str) -> int:
    """Validate a sensor state and return 0 or 1."""
    number = int(value)
    if number not in (0, 1):
        raise ValueError(f"{field_name} must be 0 or 1")
    return number


def normalize_count(value: object, field_name: str) -> int:
    """Validate a parking count in the range 0..4."""
    number = int(value)
    if not 0 <= number <= 4:
        raise ValueError(f"{field_name} must be between 0 and 4")
    return number


class ParkingDataHandler(BaseHTTPRequestHandler):
    def do_POST(self) -> None:  # noqa: N802 - required by BaseHTTPRequestHandler
        if self.path != "/log":
            self.send_error(404, "Endpoint not found")
            return

        try:
            content_length = int(self.headers.get("Content-Length", "0"))
            if content_length <= 0 or content_length > 4096:
                raise ValueError("Invalid request body size")

            raw_body = self.rfile.read(content_length)
            payload = json.loads(raw_body.decode("utf-8"))

            gate_a = normalize_binary(payload["gate_a"], "gate_a")
            gate_b = normalize_binary(payload["gate_b"], "gate_b")
            slot_1 = normalize_binary(payload["slot_1"], "slot_1")
            slot_2 = normalize_binary(payload["slot_2"], "slot_2")
            slot_3 = normalize_binary(payload["slot_3"], "slot_3")
            slot_4 = normalize_binary(payload["slot_4"], "slot_4")
            occupied = normalize_count(payload["occupied"], "occupied")
            available = normalize_count(payload["available"], "available")

            # Check consistency so malformed messages do not pollute the CSV.
            calculated_occupied = slot_1 + slot_2 + slot_3 + slot_4
            if occupied != calculated_occupied or available != 4 - occupied:
                raise ValueError("Occupied/available counts do not match slot states")

            timestamp = datetime.now().astimezone().strftime("%Y-%m-%d %H:%M:%S")
            row = [
                timestamp,
                gate_a,
                gate_b,
                slot_1,
                slot_2,
                slot_3,
                slot_4,
                occupied,
                available,
            ]

            with CSV_LOCK:
                file_exists = CSV_PATH.exists() and CSV_PATH.stat().st_size > 0
                with CSV_PATH.open("a", newline="", encoding="utf-8") as csv_file:
                    writer = csv.writer(csv_file)
                    if not file_exists:
                        writer.writerow(FIELDNAMES)
                    writer.writerow(row)
                    csv_file.flush()

            self._send_text(200, "OK")
            print(
                f"Saved {timestamp} | occupied={occupied} | available={available}",
                flush=True,
            )

        except (KeyError, TypeError, ValueError, UnicodeDecodeError, json.JSONDecodeError) as exc:
            self._send_text(400, f"Invalid telemetry: {exc}")

    def _send_text(self, status_code: int, message: str) -> None:
        body = message.encode("utf-8")
        self.send_response(status_code)
        self.send_header("Content-Type", "text/plain; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Connection", "close")
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, format_string: str, *args: object) -> None:
        # Keep the terminal output focused on successful CSV records.
        return


def main() -> None:
    server = ThreadingHTTPServer((HOST, PORT), ParkingDataHandler)
    print("Smart Parking Wi-Fi Data Logger", flush=True)
    print(f"Listening on http://{HOST}:{PORT}/log", flush=True)
    print(f"CSV output: {CSV_PATH}", flush=True)
    print("Press Ctrl+C to stop logging.", flush=True)

    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\nData logger stopped.", flush=True)
    finally:
        server.server_close()


if __name__ == "__main__":
    main()
