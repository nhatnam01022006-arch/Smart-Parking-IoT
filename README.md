# Smart Parking IoT System

An ESP32-based Smart Parking prototype that detects vehicle presence in four parking slots, controls a shared entry/exit barrier, and provides local and remote status monitoring. The system sends live status to Blynk and can also record timestamped telemetry to a CSV file on a laptop over the local Wi-Fi network. A Python analysis script generates charts and a summary from the recorded CSV data.

## Table of Contents

1. [Project Overview](#1-project-overview)
2. [System Architecture and Data Flow](#2-system-architecture-and-data-flow)
3. [Hardware Components](#3-hardware-components)
4. [ESP32 Pin Assignment](#4-esp32-pin-assignment)
5. [Software Requirements](#5-software-requirements)
6. [Arduino Libraries](#6-arduino-libraries)
7. [Blynk Configuration](#7-blynk-configuration)
8. [Firmware Configuration and Upload](#8-firmware-configuration-and-upload)
9. [Wi-Fi CSV Data Logging](#9-wi-fi-csv-data-logging)
10. [Data Analysis and Visualization](#10-data-analysis-and-visualization)
11. [CSV Data Format](#11-csv-data-format)
12. [Troubleshooting](#12-troubleshooting)
13. [Repository Structure and Data Files](#13-repository-structure-and-data-files)
14. [Limitations and Project Scope](#14-limitations-and-project-scope)

## 1. Project Overview

The project uses an ESP32 microcontroller and six digital IR sensors to monitor four parking slots and vehicle movement at a shared entry/exit gate.

### Main Features

- Detects occupancy in four individual parking slots.
- Uses Gate A and Gate B to identify the direction of vehicle movement.
- Calculates the number of occupied and available parking spaces.
- Controls an SG90 servo barrier and a traffic-light module.
- Displays local parking and gate information on a 16x2 I2C LCD.
- Publishes live system states to a Blynk IoT dashboard.
- Sends timestamped telemetry over Wi-Fi to a Python server on a laptop.
- Stores collected records in a local CSV file and generates analysis charts.

## 2. System Architecture and Data Flow

The system has two independent Wi-Fi data destinations: Blynk Cloud for remote dashboard monitoring and a Python server on the laptop for local CSV recording.

```mermaid
flowchart TD
    A[6 IR Sensors] --> B[ESP32]
    B --> C[Sensor Filtering and Occupancy Calculation]
    C --> D[Servo Barrier, Traffic Light and LCD]
    C --> E[Blynk Cloud]
    E --> F[Blynk Dashboard]
    C -->|HTTP POST over local Wi-Fi| G[Python Data Logger on Laptop]
    G --> H[parking_data.csv]
    H --> I[analyze_data.py]
    I --> J[SVG Charts and Summary CSV]
```

- **Local control:** The ESP32 reads the sensors, filters short signal fluctuations, calculates parking occupancy, and controls the gate, traffic light, and LCD.
- **Blynk monitoring:** The ESP32 publishes the current system state to Blynk when the cloud connection is available.
- **CSV logging:** A FreeRTOS task on the ESP32 sends a JSON snapshot to the laptop's Python HTTP server approximately once per second while Wi-Fi is connected.
- **Data analysis:** `analyze_data.py` reads the CSV file and creates two SVG charts and a summary CSV.

The ESP32 can be powered by a suitable power bank during operation. The laptop must remain powered on and the Python data logger must be running for new CSV records to be saved. Blynk monitoring and laptop CSV logging are separate destinations.

## 3. Hardware Components

| Component | Quantity | Purpose |
|---|---:|---|
| ESP32 development board | 1 | Main controller and Wi-Fi communication |
| Digital IR sensors | 6 | Two gate sensors and four parking-slot sensors |
| SG90 servo motor | 1 | Barrier movement |
| 16x2 LCD with I2C backpack | 1 | Local status display |
| Traffic-light module / LEDs | 1 | Gate status indication |
| Power bank / suitable power supply | As required | Portable power for the prototype |
| Breadboard and jumper wires | As required | Circuit connections |

**Hardware notes:**

- GPIO34, GPIO35, GPIO36, and GPIO39 on the ESP32 are input-only pins and do not provide internal pull-up resistors. The IR sensor output circuit must provide valid logic levels.
- The current firmware uses `LOW` as the active detection level for the IR sensors. Adjust `SENSOR_ACTIVE_LEVEL` if the installed sensor modules behave differently.
- Use a suitable supply for the servo and other 5V components, and connect grounds together where separate supplies are used. Do not apply 5V logic signals directly to ESP32 GPIO pins.

## 4. ESP32 Pin Assignment

| Component | ESP32 GPIO |
|---|---:|
| Gate Sensor A | GPIO 32 |
| Gate Sensor B | GPIO 33 |
| Parking Slot 1 | GPIO 34 |
| Parking Slot 2 | GPIO 35 |
| Parking Slot 3 | GPIO 36 |
| Parking Slot 4 | GPIO 39 |
| Servo signal | GPIO 18 |
| Red traffic light | GPIO 25 |
| Yellow traffic light | GPIO 26 |
| Green traffic light | GPIO 27 |
| LCD SDA | GPIO 21 |
| LCD SCL | GPIO 22 |

The LCD I2C address used by the current setup is `0x27`.

## 5. Software Requirements

### Required software

- Arduino IDE.
- ESP32 board package for Arduino IDE.
- Python 3.10 or newer.
- Visual Studio Code or another editor (optional, for editing and running the Python scripts).
- A Blynk IoT account and an internet connection for cloud monitoring.
- A Wi-Fi network accessible to both the ESP32 and the laptop. The ESP32 requires a 2.4 GHz Wi-Fi network.

### Python dependencies

The current `data_logger.py` and `analyze_data.py` use Python standard-library modules only. No `pip install` command is required for these two scripts. `analyze_data.py` writes SVG charts directly and does not require pandas or matplotlib.

## 6. Arduino Libraries

Install these libraries through Arduino IDE Library Manager:

| Library | Purpose |
|---|---|
| Blynk | Blynk IoT cloud communication |
| ESP32Servo | SG90 servo control |
| LiquidCrystal_I2C | I2C LCD control |

`Arduino`, `Wire`, `WiFi`, `WiFiClient`, and `HTTPClient` are provided by the Arduino/ESP32 board package and should not be installed as separate third-party libraries.

## 7. Blynk Configuration

1. Sign in to Blynk IoT.
2. Create a Blynk Template for the Smart Parking project.
3. Create a device from that template and obtain its device Auth Token.
4. Configure the Datastreams and dashboard widgets.
5. Use the following Virtual Pin mapping in the dashboard:

| Virtual Pin | Data | Values / Meaning |
|---|---|---|
| V0 | Gate A sensor | `0` = clear, `1` = detected |
| V1 | Gate B sensor | `0` = clear, `1` = detected |
| V2 | Parking Slot 1 | `0` = free, `1` = occupied |
| V3 | Parking Slot 2 | `0` = free, `1` = occupied |
| V4 | Parking Slot 3 | `0` = free, `1` = occupied |
| V5 | Parking Slot 4 | `0` = free, `1` = occupied |
| V6 | Vehicle direction | `0` = waiting, `1` = entering, `2` = exiting |
| V7 | Gate status | `0` = closed, `1` = opening, `2` = open, `3` = closing |
| V8 | Not used | Reserved / unused in the current firmware |
| V9 | Traffic-light status | `0` = red, `1` = yellow, `2` = green |
| V10 | Occupied count | Integer from `0` to `4` |
| V11 | Available count | Integer from `0` to `4` |
| V12 | LCD line 1 | Text |
| V13 | LCD line 2 | Text |

Configure widget types and enum labels consistently with the values above. The firmware publishes changed values during normal operation and sends an initial state snapshot after a Blynk connection.

## 8. Firmware Configuration and Upload

### 8.1 Configure credentials

Open `Smart_Parking.ino` and replace the placeholders with your own values:

```cpp
#define BLYNK_TEMPLATE_ID   "YOUR_BLYNK_TEMPLATE_ID"
#define BLYNK_TEMPLATE_NAME "Smart Parking"
#define BLYNK_AUTH_TOKEN    "YOUR_BLYNK_DEVICE_AUTH_TOKEN"

char wifiSsid[] = "YOUR_WIFI_SSID";
char wifiPass[] = "YOUR_WIFI_PASSWORD";
```

Keep the Blynk template definitions above `#include <BlynkSimpleEsp32.h>`, because the Blynk library reads these definitions during compilation. Also place the standard headers before declarations that use their types. In particular, include `Arduino.h` and `stdint.h` before declaring `const uint16_t DATA_LOGGER_PORT`.

### 8.2 Configure the laptop IP address

The ESP32 sends CSV telemetry to the laptop's local IPv4 address. Find the laptop's IPv4 address:

1. Connect the laptop to the Wi-Fi network that the ESP32 will use.
2. Open Windows Command Prompt or PowerShell.
3. Run:

   ```powershell
   ipconfig
   ```

4. Under the active Wi-Fi adapter, find `IPv4 Address` (not the default gateway or IPv6 address).
5. Enter that address in `Smart_Parking.ino`:

   ```cpp
   const char* DATA_LOGGER_IP = "192.168.1.100"; // Example only: replace with your laptop IPv4
   const uint16_t DATA_LOGGER_PORT = 5000;
   const unsigned long DATA_LOGGER_INTERVAL_MS = 1000;
   ```

The example address above is not a fixed project address. Use the actual IPv4 address shown on your laptop. Do not use `0.0.0.0` or `127.0.0.1` in `DATA_LOGGER_IP`.

### 8.3 Select board and upload

1. Connect the ESP32 to the laptop with a USB cable for programming.
2. Open `Smart_Parking.ino` in Arduino IDE.
3. Install the ESP32 board package if it is not already installed.
4. Select **ESP32 Dev Module** (or the matching board for your hardware) under **Tools > Board**.
5. Select the correct port under **Tools > Port**.
6. Verify/compile the sketch.
7. Upload the firmware.
8. After uploading, the ESP32 can be powered from the power bank for standalone operation. The laptop must still be on the same local network and run the Python server for CSV logging.

## 9. Wi-Fi CSV Data Logging

### 9.1 How it works

The ESP32 sends an HTTP POST request to the Python server at:

```text
http://<LAPTOP_IPV4>:5000/log
```

The Python server listens on `0.0.0.0` and port `5000`. It validates the received sensor states and occupancy counts, adds a timestamp using the laptop's local time, and appends the record to `parking_data.csv` in the same folder as `data_logger.py`.

### 9.2 Start the Python server

1. Ensure `data_logger.py` is in the project folder.
2. Open that folder in Visual Studio Code.
3. Open **Terminal > New Terminal**.
4. Start the logger:

   ```powershell
   python data_logger.py
   ```

5. The terminal should display a message similar to:

   ```text
   Smart Parking Wi-Fi Data Logger
   Listening on http://0.0.0.0:5000/log
   CSV output: D:\Smart-Parking-IoT\parking_data.csv
   Press Ctrl+C to stop logging.
   ```

6. If Windows Firewall prompts for permission, allow Python on **Private networks**. The laptop must be reachable from the ESP32 on TCP port `5000`.
7. Start or power-cycle the ESP32. Confirm that it connects to Wi-Fi and that the Python terminal begins displaying `Saved ...` messages.

**Network requirements:**

- The ESP32 and laptop must be connected to the same local network/subnet.
- Use the laptop's current IPv4 address in `DATA_LOGGER_IP`. If the laptop receives a different IP address later, update the firmware configuration and upload it again.
- Some guest Wi-Fi networks enable client/AP isolation and prevent devices from communicating with each other. Use a network that allows local device-to-device communication.
- The Python server must remain running while data is being collected. If the server is stopped or the laptop is offline, records are not stored on the laptop during that period; the current firmware does not backfill missed records later.

### 9.3 Stop the logger

Press `Ctrl+C` in the Python terminal. Previously recorded rows remain in `parking_data.csv`. The ESP32 and Blynk can continue operating, but laptop CSV recording stops until the Python server is started again.

## 10. Data Analysis and Visualization

The `analyze_data.py` script reads `parking_data.csv`, validates the records, calculates summary statistics, and creates report-ready SVG charts. The current script uses only Python's standard library.

### 10.1 Run the analysis

For a consistent analysis snapshot, stop the Python data logger with `Ctrl+C` before running the analysis. Then run:

```powershell
python -m py_compile analyze_data.py
python analyze_data.py
```

The first command checks Python syntax. The second command performs the analysis. The script creates an `analysis_results` folder containing:

```text
analysis_results/
├── parking_occupancy_vs_time.svg
├── parking_slot_utilization.svg
└── parking_summary.csv
```

Open the SVG files in a web browser or another SVG-compatible application. The summary CSV can be opened with a spreadsheet application or a text editor.

### 10.2 Generated visualizations

**1. Parking Occupancy vs Time**

- Line chart showing the number of occupied and available slots over time.
- The Y-axis ranges from 0 to 4 because the prototype has four parking spaces.
- Recording gaps longer than five seconds are shown as breaks rather than being connected as if continuous data had been collected.

**2. Parking Slot Utilization**

- Bar chart comparing the percentage of recorded samples in which each individual slot was occupied.
- This is a sample-based utilization percentage, not a time-weighted utilization value if sample intervals are irregular.

### 10.3 Summary metrics

The script also exports metrics such as:

- Total valid records and skipped invalid records.
- Start and end timestamps.
- Average occupied and available spaces.
- Maximum occupancy and minimum available spaces.
- Number of full-capacity records.
- Duplicate timestamps and recording gaps longer than five seconds.
- Average sample interval.
- Occupied-sample percentage for each parking slot.

The slot utilization calculation is:

\[
U_i = \frac{\text{Number of valid records where Slot } i \text{ is occupied}}{\text{Total valid records}} \times 100\%
\]

Running `analyze_data.py` again updates/replaces the files with the latest analysis based on the current CSV. Rename or copy the existing `analysis_results` folder before rerunning if you want to preserve an earlier set of charts and summary files.

## 11. CSV Data Format

The logger creates the following columns:

| Column | Description |
|---|---|
| `Timestamp` | Laptop local time when the Python server received the record |
| `Gate_A` | Gate A state: `0` = clear, `1` = detected |
| `Gate_B` | Gate B state: `0` = clear, `1` = detected |
| `Slot_1` | Slot 1: `0` = free, `1` = occupied |
| `Slot_2` | Slot 2: `0` = free, `1` = occupied |
| `Slot_3` | Slot 3: `0` = free, `1` = occupied |
| `Slot_4` | Slot 4: `0` = free, `1` = occupied |
| `Occupied` | Total occupied slots, from `0` to `4` |
| `Available` | Total available slots, calculated as `4 - Occupied` |

The CSV logger appends new records to the existing file. It writes the header when the file is first created or is empty. The timestamp is generated by the laptop, not by the ESP32.

## 12. Troubleshooting

| Issue | Possible cause and action |
|---|---|
| ESP32 does not connect to Wi-Fi | Check SSID/password, use a 2.4 GHz network, and confirm the network has internet access for Blynk. |
| Python server does not start | Confirm Python 3.10+ is installed and port `5000` is not already being used by another process. |
| Python server starts but no CSV rows arrive | Check `DATA_LOGGER_IP`, confirm both devices are on the same local network, allow Python through Windows Firewall on Private networks, and make sure the server is running. |
| Serial Monitor reports HTTP POST errors | Check the laptop IP address, TCP port `5000`, firewall, and local network isolation settings. |
| Blynk remains disconnected | Check Template ID, Template Name, device Auth Token, Wi-Fi internet access, and the Serial Monitor. The firmware attempts cloud reconnection while the gate is idle and both gate sensors are clear. |
| `parking_data.csv` is not updating | Look for `Saved ...` messages in the Python server terminal and confirm the CSV path printed at server startup. |
| Analysis says CSV is missing | Put `parking_data.csv` in the same folder as `analyze_data.py`, or run the script from the project that contains both files. |
| Analysis reports invalid records | Check that the CSV header and binary/count values match the format in [CSV Data Format](#11-csv-data-format). |
| Charts are not visible in VS Code | Open the `.svg` files in a web browser or an SVG-compatible application. |

## 13. Repository Structure and Data Files

The repository is organized as follows:

```text
Smart-Parking-IoT/
├── Smart_Parking.ino       # ESP32 firmware: gate, sensors, LCD, Blynk and Wi-Fi logging
├── data_logger.py          # Laptop HTTP server that appends telemetry to CSV
├── analyze_data.py         # CSV validation, statistics and SVG chart generation
├── requirements.txt        # Python dependency notes (current scripts use standard library only)
├── README.md               # Project and setup documentation
├── .gitignore              # Excludes generated/private files from Git
├── parking_data.csv        # Generated locally when the logger receives data; not committed
└── analysis_results/       # Generated locally by analyze_data.py; not committed
```

`parking_data.csv` and `analysis_results/` are generated outputs. They are intended to remain on the laptop and are excluded from GitHub. The source scripts and setup instructions are committed so that another user can reproduce the logging and analysis process.

### Security

- Never commit real Wi-Fi passwords, Blynk Auth Tokens, or other credentials to a public repository.
- Keep local credentials in your working copy only, and check `git status` before committing.
- If a real token or password has previously been exposed in a public repository, revoke/rotate it.

## 14. Limitations and Project Scope

- The prototype monitors four parking slots and one shared entry/exit gate.
- CSV history is stored on the laptop, not on the ESP32 or in a database. The laptop and Python server must be online to record new rows.
- If Wi-Fi or the Python server is unavailable, the current system does not queue missed telemetry for later upload.
- The project is a demonstration and experimental prototype; it is not a certified access-control or vehicle-safety system.
