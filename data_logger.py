
import serial
import csv
from datetime import datetime

SERIAL_PORT = "COM3"
BAUD_RATE = 115200

CSV_FILE = "parking_data.csv"

ser = serial.Serial(
    SERIAL_PORT,
    BAUD_RATE,
    timeout=2
)

print("Smart Parking Data Logger Started")

with open(CSV_FILE, "a", newline="") as file:

    writer = csv.writer(file)

    # Write header if file is empty
    if file.tell() == 0:
        writer.writerow([
            "Timestamp",
            "Gate_A",
            "Gate_B",
            "Slot_1",
            "Slot_2",
            "Slot_3",
            "Slot_4",
            "Occupied",
            "Available"
        ])

    try:
        while True:

            line = ser.readline().decode(
                "utf-8", errors="ignore"
            ).strip()

            if not line.startswith("DATA,"):
                continue

            values = line.split(",")

            if len(values) != 9:
                continue

            timestamp = datetime.now().strftime(
                "%Y-%m-%d %H:%M:%S"
            )

            data = [timestamp] + values[1:]

            writer.writerow(data)
            file.flush()

            print(data)

    except KeyboardInterrupt:
        print("\nLogging stopped.")

    finally:
        ser.close()
