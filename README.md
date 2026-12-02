# Smart Parking IoT System

## 1. Project Overview

This project implements an IoT-based Smart Parking System using an ESP32 microcontroller.

The system automatically detects parking slot occupancy, controls a shared entry/exit gate, and provides real-time parking information through a Blynk IoT dashboard.

### Main Features
- Automatic vehicle detection in four parking slots.
- Automated entry and exit gate control.
- Real-time parking availability calculation.
- Local status indication using an LCD and traffic light.
- Remote monitoring through Blynk IoT.

## 2. Hardware Components

| Component | Quantity |
|---|---:|
| ESP32 | 1 |
| IR Sensors | 6 |
| SG90 Servo Motor | 1 |
| 16x2 I2C LCD | 1 |
| Traffic Light Module | 1 |
| Breadboard and Jumper Wires | As required |

## 3. Pin Assignment

The following table shows the GPIO connections between the ESP32 and the hardware components.

| Component | ESP32 GPIO |
|---|---|
| Gate Sensor A | GPIO 32 |
| Gate Sensor B | GPIO 33 |
| Parking Slot 1 | GPIO 34 |
| Parking Slot 2 | GPIO 35 |
| Parking Slot 3 | GPIO 36 |
| Parking Slot 4 | GPIO 39 |
| Servo Motor | GPIO 18 |
| Red LED | GPIO 25 |
| Yellow LED | GPIO 26 |
| Green LED | GPIO 27 |
| LCD SDA | GPIO 21 |
| LCD SCL | GPIO 22 |

LCD I2C address: `0x27`.

## 4. Software Requirements

- Arduino IDE
- ESP32 Board Package
- USB driver for the ESP32 board
- Internet connection for Blynk integration

## 5. Required Libraries

- Blynk
- ESP32Servo
- LiquidCrystal_I2C
- Wire
- WiFi
- ESP32 Board Package
Install the required libraries through Arduino IDE Library Manager where applicable.

## 6. Blynk Configuration

1. Create a Blynk account.
2. Create a Blynk Template.
3. Configure the required Datastreams.
4. Create the Blynk dashboard.
5. Configure the Wi-Fi credentials and Blynk Auth Token locally.

Never publish actual Wi-Fi passwords or authentication tokens.

## 7. Installation Instructions

1. Clone or download this repository.
2. Open `Smart_Parking.ino` in Arduino IDE.
3. Install the ESP32 board package.
4. Install the required libraries.
5. Configure Wi-Fi credentials and Blynk Auth Token.
6. Check the GPIO pin assignments.
7. Connect the ESP32 to your computer.

## 8. How to Run

1. Select the correct ESP32 board.
2. Select the corresponding COM port.
3. Verify and compile the source code.
4. Upload the firmware to the ESP32.
5. Power the hardware prototype.
6. Open the Blynk dashboard to monitor the parking system.

## 9. Troubleshooting

| Issue | Possible Solution |
|---|---|
| IR sensor false detection | Adjust sensor sensitivity and debounce settings |
| Servo does not operate | Check power supply and GPIO connections |
| LCD not displaying | Check I2C wiring and address |
| Wi-Fi connection failure | Verify Wi-Fi credentials |
| Blynk dashboard not updating | Check internet connection and Auth Token |

## 10. Project Scope

The current prototype supports four parking slots and one shared entry/exit gate. It is designed for demonstration and experimental testing.