// =====================================================
// BLYNK SETTINGS - REPLACE THESE PLACEHOLDERS
// =====================================================
#define ENABLE_BLYNK
#define BLYNK_TEMPLATE_ID   "YOUR_BLYNK_TEMPLATE_ID"
#define BLYNK_TEMPLATE_NAME "Smart Parking"
#define BLYNK_AUTH_TOKEN    "YOUR_BLYNK_AUTH_TOKEN"
#define BLYNK_PRINT Serial

char wifiSsid[] = "YOUR_WIFI_SSID";
char wifiPass[] = "YOUR_WIFI_PASSWORD";

// =====================================================
// WI-FI CSV LOGGER CONFIGURATION
// =====================================================
// Set this to the laptop's IPv4 address on the SAME local Wi-Fi network.
// Find it in Windows Terminal with: ipconfig
const char* DATA_LOGGER_IP = "192.168.1.4";
const uint16_t DATA_LOGGER_PORT = 5000;
const unsigned long DATA_LOGGER_INTERVAL_MS = 1000;

#include <Arduino.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <ESP32Servo.h>
#include <string.h>

#ifdef ENABLE_BLYNK
  #include <WiFi.h>
  #include <WiFiClient.h>
  #include <HTTPClient.h>
  #include <BlynkSimpleEsp32.h>
#endif

// =====================================================
// SMART PARKING - SHARED HARDWARE CONFIGURATION
// =====================================================

// Gate sensors
#define GATE_A_PIN 32
#define GATE_B_PIN 33

// Four parking-slot sensors
#define SLOT_1_PIN 34
#define SLOT_2_PIN 35
#define SLOT_3_PIN 36
#define SLOT_4_PIN 39

// Servo signal
#define SERVO_PIN 18

// Traffic-light signal pins
#define RED_PIN    25
#define YELLOW_PIN 26
#define GREEN_PIN  27

// LCD1602 I2C
#define SDA_PIN 21
#define SCL_PIN 22
#define LCD_ADDRESS 0x27   // Your LCD scanner previously found 0x27

// =====================================================
// CONFIGURATION - ADJUST ONLY IF YOUR MODULE NEEDS IT
// =====================================================

// Your FC-51 sensors previously tested LOW when detecting an object.
#define SENSOR_ACTIVE_LEVEL LOW

// Set false if your traffic-light module is active-low.
#define TRAFFIC_ACTIVE_HIGH true

// Barrier angles. Adjust to your mechanical installation.
const int SERVO_CLOSED_ANGLE = 10;
const int SERVO_OPEN_ANGLE   = 85;

// Faster but still gradual servo movement:
// 75 degrees / 2 degrees every 15 ms ~= 0.57 seconds.
const int SERVO_STEP_DEGREES = 2;
const unsigned long SERVO_STEP_INTERVAL_MS = 15;

// Keep servo holding the OPEN position. Detach only after it closes.
const unsigned long SERVO_RELEASE_DELAY_MS = 600;

// Sensor and gate timing
const unsigned long SENSOR_DEBOUNCE_MS = 35;
const unsigned long GATE_CLEAR_DELAY_MS = 1300;
const unsigned long PASSAGE_NO_CROSS_TIMEOUT_MS = 10000;

// Serial and LCD refresh
const unsigned long SERIAL_INTERVAL_MS = 1000;
const unsigned long LCD_INTERVAL_MS = 250;

// =====================================================
// SENSOR STRUCTURE
// =====================================================

struct IRSensor {
  uint8_t pin;
  bool stable;
  bool candidate;
  unsigned long candidateSince;
};

IRSensor gateA = {GATE_A_PIN, false, false, 0};
IRSensor gateB = {GATE_B_PIN, false, false, 0};
IRSensor slot1 = {SLOT_1_PIN, false, false, 0};
IRSensor slot2 = {SLOT_2_PIN, false, false, 0};
IRSensor slot3 = {SLOT_3_PIN, false, false, 0};
IRSensor slot4 = {SLOT_4_PIN, false, false, 0};

// =====================================================
// SYSTEM STATE
// =====================================================

enum GateState {
  GATE_CLOSED,
  GATE_OPENING,
  GATE_OPEN,
  GATE_CLOSING
};

enum DirectionState {
  DIR_WAITING,
  DIR_ENTERING,
  DIR_EXITING
};

GateState gateState = GATE_CLOSED;
DirectionState lastDirection = DIR_WAITING;

Servo parkingServo;
bool servoAttached = false;
bool servoMoving = false;
int currentServoAngle = SERVO_CLOSED_ANGLE;
int targetServoAngle = SERVO_CLOSED_ANGLE;
unsigned long lastServoStepAt = 0;
unsigned long servoReleaseAt = 0;

// Gate-passage tracking for a barrier located BETWEEN sensor A and sensor B.
// A is on the entry/outside side; B is on the exit/inside side.
bool passageActive = false;
bool secondSensorSeen = false;
bool entryDenied = false;
char approachSensor = 0;
unsigned long passageStartedAt = 0;
unsigned long gateClearSince = 0;

// LCD
LiquidCrystal_I2C* lcd = nullptr;
bool lcdReady = false;
unsigned long lastLCDUpdate = 0;
char lastLCDLine1[17] = "";
char lastLCDLine2[17] = "";

unsigned long lastSerialAt = 0;

// =====================================================
// SENSOR FUNCTIONS
// =====================================================

bool readSensorActive(uint8_t pin) {
  return digitalRead(pin) == SENSOR_ACTIVE_LEVEL;
}

void initializeSensor(IRSensor &sensor) {
  // FC-51 modules usually provide their own OUT pull-up.
  // GPIO34/35/36/39 do not have internal pull-ups on ESP32.
  pinMode(sensor.pin, INPUT);
  bool initial = readSensorActive(sensor.pin);
  sensor.stable = initial;
  sensor.candidate = initial;
  sensor.candidateSince = millis();
}

// Returns true only when the sensor becomes DETECTED.
bool updateSensor(IRSensor &sensor) {
  const bool raw = readSensorActive(sensor.pin);

  if (raw != sensor.candidate) {
    sensor.candidate = raw;
    sensor.candidateSince = millis();
  }

  if (sensor.candidate != sensor.stable &&
      millis() - sensor.candidateSince >= SENSOR_DEBOUNCE_MS) {
    sensor.stable = sensor.candidate;
    return sensor.stable;
  }

  return false;
}

// =====================================================
// PARKING COUNTS
// =====================================================

int getOccupiedCount() {
  return (slot1.stable ? 1 : 0) +
         (slot2.stable ? 1 : 0) +
         (slot3.stable ? 1 : 0) +
         (slot4.stable ? 1 : 0);
}

int getAvailableCount() {
  return 4 - getOccupiedCount();
}

// =====================================================
// TRAFFIC LIGHT
// =====================================================

void setTrafficOutput(uint8_t pin, bool on) {
  if (TRAFFIC_ACTIVE_HIGH) {
    digitalWrite(pin, on ? HIGH : LOW);
  } else {
    digitalWrite(pin, on ? LOW : HIGH);
  }
}

void setTrafficLight(bool red, bool yellow, bool green) {
  setTrafficOutput(RED_PIN, red);
  setTrafficOutput(YELLOW_PIN, yellow);
  setTrafficOutput(GREEN_PIN, green);
}

void updateTrafficLight() {
  switch (gateState) {
    case GATE_CLOSED:
      setTrafficLight(true, false, false);
      break;
    case GATE_OPENING:
    case GATE_CLOSING:
      setTrafficLight(false, true, false);
      break;
    case GATE_OPEN:
      setTrafficLight(false, false, true);
      break;
  }
}

// =====================================================
// SERVO CONTROL - NON-BLOCKING, FASTER MOVEMENT
// =====================================================

void attachServoIfNeeded() {
  if (!servoAttached) {
    parkingServo.setPeriodHertz(50);
    parkingServo.attach(SERVO_PIN, 500, 2400);
    servoAttached = true;
    parkingServo.write(currentServoAngle);
  }
}

void commandServo(int angle) {
  angle = constrain(angle, 0, 180);
  attachServoIfNeeded();
  targetServoAngle = angle;
  servoMoving = (currentServoAngle != targetServoAngle);
  lastServoStepAt = millis();
  servoReleaseAt = 0;
}

void openGate(bool allowReopenWhileClosing = false) {
  if (gateState == GATE_OPEN || gateState == GATE_OPENING) return;
  if (gateState == GATE_CLOSING && !allowReopenWhileClosing) return;

  Serial.println("[GATE] OPENING");
  gateState = GATE_OPENING;
  gateClearSince = 0;
  commandServo(SERVO_OPEN_ANGLE);
  updateTrafficLight();
}

void closeGate() {
  if (gateState != GATE_OPEN) return;

  Serial.println("[GATE] CLOSING");
  gateState = GATE_CLOSING;
  commandServo(SERVO_CLOSED_ANGLE);
  updateTrafficLight();
}

void updateServo() {
  const unsigned long now = millis();

  if (servoMoving && now - lastServoStepAt >= SERVO_STEP_INTERVAL_MS) {
    lastServoStepAt = now;

    if (currentServoAngle < targetServoAngle) {
      currentServoAngle = min(currentServoAngle + SERVO_STEP_DEGREES,
                              targetServoAngle);
    } else if (currentServoAngle > targetServoAngle) {
      currentServoAngle = max(currentServoAngle - SERVO_STEP_DEGREES,
                              targetServoAngle);
    }

    parkingServo.write(currentServoAngle);

    if (currentServoAngle == targetServoAngle) {
      servoMoving = false;

      if (gateState == GATE_OPENING) {
        gateState = GATE_OPEN;
        // Keep servo attached while open so it can hold the barrier.
        servoReleaseAt = 0;
        Serial.println("[GATE] OPEN");
      } else if (gateState == GATE_CLOSING) {
        gateState = GATE_CLOSED;
        // Detach only after the gate is closed and settled.
        servoReleaseAt = now + SERVO_RELEASE_DELAY_MS;
        Serial.println("[GATE] CLOSED");
      }

      updateTrafficLight();
    }
  }

  if (!servoMoving && servoAttached && gateState == GATE_CLOSED &&
      servoReleaseAt != 0 && now >= servoReleaseAt) {
    parkingServo.detach();
    servoAttached = false;
    servoReleaseAt = 0;
    Serial.println("[SERVO] Detached at closed position");
  }
}

// =====================================================
// GATE DIRECTION + BARRIER CONTROL
// Barrier is physically BETWEEN Gate A and Gate B.
// First sensor = approach side and opens the barrier immediately.
// Opposite sensor = confirms that the vehicle crossed the barrier.
// A first means ENTERING; B first means EXITING.
// =====================================================

void resetPassageTracking() {
  passageActive = false;
  secondSensorSeen = false;
  entryDenied = false;
  approachSensor = 0;
  passageStartedAt = 0;
  gateClearSince = 0;
}

void confirmOppositeSensor(char sensor) {
  if (!passageActive || entryDenied || secondSensorSeen) return;

  const bool expectedOpposite =
    (approachSensor == 'A' && sensor == 'B') ||
    (approachSensor == 'B' && sensor == 'A');

  if (expectedOpposite) {
    secondSensorSeen = true;
    Serial.print("[GATE] Crossing confirmed: ");
    Serial.print(approachSensor);
    Serial.print(" -> ");
    Serial.println(sensor);
  }
}

void beginPassage(char firstSensor) {
  if (passageActive) return;

  passageActive = true;
  secondSensorSeen = false;
  entryDenied = false;
  approachSensor = firstSensor;
  passageStartedAt = millis();
  gateClearSince = 0;

  if (firstSensor == 'A') {
    // A is installed on the entry/outside side.
    lastDirection = DIR_ENTERING;
    Serial.println("[DIRECTION] ENTERING - Gate A approached first");

    if (getAvailableCount() <= 0) {
      entryDenied = true;
      Serial.println("[PARKING] FULL - ENTRY DENIED; barrier stays closed");
      updateTrafficLight();
      return;
    }

    Serial.println("[PARKING] Entry allowed - opening before vehicle reaches barrier");
  } else {
    // B is installed on the inside/exit side.
    lastDirection = DIR_EXITING;
    Serial.println("[DIRECTION] EXITING - Gate B approached first");
    Serial.println("[PARKING] Exit allowed");
  }

  // IMPORTANT: open as soon as the NEAR-SIDE sensor detects the vehicle.
  // Do not wait for the far-side sensor; it is beyond the barrier.
  openGate(true);
}

void updateGateDetection(bool edgeA, bool edgeB) {
  // If no vehicle is currently being served, the first sensor determines
  // which side the vehicle is approaching from.
  if (!passageActive) {
    if (edgeA && edgeB) {
      // Both sensors were debounced in this loop. Recover order from
      // the first raw-transition timestamps where possible.
      const int32_t delta = (int32_t)(gateA.candidateSince - gateB.candidateSince);
      if (delta < 0) {
        beginPassage('A');
        confirmOppositeSensor('B');
      } else if (delta > 0) {
        beginPassage('B');
        confirmOppositeSensor('A');
      } else {
        Serial.println("[GATE] A and B triggered simultaneously; direction ambiguous");
      }
    } else if (edgeA) {
      beginPassage('A');
    } else if (edgeB) {
      beginPassage('B');
    }
    return;
  }

  // A passage is already active. Keep sampling the far-side sensor even
  // while the servo is OPENING or OPEN. This confirms that the vehicle
  // has crossed the barrier.
  if (approachSensor == 'A' && edgeB) {
    confirmOppositeSensor('B');
  } else if (approachSensor == 'B' && edgeA) {
    confirmOppositeSensor('A');
  }
}

void updateAutomaticGateClosing() {
  if (!passageActive) return;

  const bool bothClear = !gateA.stable && !gateB.stable;

  // An entry vehicle was denied because the parking area was full.
  // Do not move the barrier. Clear the denied request after it retreats.
  if (entryDenied) {
    if (bothClear) {
      Serial.println("[GATE] Denied approach cleared");
      resetPassageTracking();
    }
    return;
  }

  if (!bothClear) {
    gateClearSince = 0;
    return;
  }

  if (gateClearSince == 0) {
    gateClearSince = millis();
  }

  // Normal close: far-side sensor has confirmed the crossing and both
  // sensors are clear for the safety delay.
  if (secondSensorSeen &&
      millis() - gateClearSince >= GATE_CLEAR_DELAY_MS) {
    Serial.println("[GATE] Vehicle passed; closing barrier");
    resetPassageTracking();
    closeGate();
    return;
  }

  // Recovery for a vehicle that approached then reversed before reaching
  // the far-side sensor. Keep the barrier open for a longer grace period.
  // For real vehicle safety, use an additional presence sensor/beam in
  // the barrier zone; two point sensors cannot prove that the gap is clear.
  if (!secondSensorSeen &&
      millis() - passageStartedAt >= PASSAGE_NO_CROSS_TIMEOUT_MS &&
      millis() - gateClearSince >= GATE_CLEAR_DELAY_MS) {
    Serial.println("[GATE] No opposite-sensor confirmation; closing after timeout");
    resetPassageTracking();
    closeGate();
  }
}

// =====================================================
// LCD
// =====================================================

uint8_t findLCDAddress() {
  Serial.println("[LCD] Scanning I2C...");
  for (uint8_t address = 0x08; address <= 0x77; address++) {
    Wire.beginTransmission(address);
    if (Wire.endTransmission() == 0) {
      Serial.print("[LCD] I2C device found: 0x");
      Serial.println(address, HEX);
      return address;
    }
  }
  return 0;
}

void printLCDLine(uint8_t row, const char* message) {
  char buffer[17];
  snprintf(buffer, sizeof(buffer), "%-16.16s", message);
  lcd->setCursor(0, row);
  lcd->print(buffer);
}

const char* gateStateText() {
  switch (gateState) {
    case GATE_CLOSED:  return "CLOSED";
    case GATE_OPENING: return "OPENING";
    case GATE_OPEN:    return "OPEN";
    case GATE_CLOSING: return "CLOSING";
  }
  return "UNKNOWN";
}

const char* directionText() {
  switch (lastDirection) {
    case DIR_ENTERING: return "IN";
    case DIR_EXITING:  return "OUT";
    default:           return "WAIT";
  }
}

void buildLCDLines(char* line1, char* line2) {
  snprintf(line1, 17, "OCC:%d FREE:%d", getOccupiedCount(), getAvailableCount());
  snprintf(line2, 17, "GATE:%s DIR:%s", gateStateText(), directionText());
}

void updateLCD() {
  if (!lcdReady) return;
  if (millis() - lastLCDUpdate < LCD_INTERVAL_MS) return;
  lastLCDUpdate = millis();

  char line1[17];
  char line2[17];
  buildLCDLines(line1, line2);

  if (strcmp(line1, lastLCDLine1) != 0) {
    printLCDLine(0, line1);
    strncpy(lastLCDLine1, line1, 16);
    lastLCDLine1[16] = '\0';
  }

  if (strcmp(line2, lastLCDLine2) != 0) {
    printLCDLine(1, line2);
    strncpy(lastLCDLine2, line2, 16);
    lastLCDLine2[16] = '\0';
  }
}

// =====================================================
// SERIAL DIAGNOSTICS
// =====================================================

void printSystemStatus() {
  if (millis() - lastSerialAt < SERIAL_INTERVAL_MS) return;
  lastSerialAt = millis();

  Serial.println();
  Serial.println("========== SMART PARKING ==========");
  Serial.print("Gate A: "); Serial.println(gateA.stable ? "DETECTED" : "CLEAR");
  Serial.print("Gate B: "); Serial.println(gateB.stable ? "DETECTED" : "CLEAR");
  Serial.print("Slot 1: "); Serial.println(slot1.stable ? "OCCUPIED" : "FREE");
  Serial.print("Slot 2: "); Serial.println(slot2.stable ? "OCCUPIED" : "FREE");
  Serial.print("Slot 3: "); Serial.println(slot3.stable ? "OCCUPIED" : "FREE");
  Serial.print("Slot 4: "); Serial.println(slot4.stable ? "OCCUPIED" : "FREE");
  Serial.print("Occupied: "); Serial.println(getOccupiedCount());
  Serial.print("Available: "); Serial.println(getAvailableCount());
  Serial.print("Gate state: "); Serial.println(gateStateText());
  Serial.print("Direction: "); Serial.println(directionText());
  Serial.print("Servo angle: "); Serial.println(currentServoAngle);
#ifdef ENABLE_BLYNK
  Serial.print("WiFi: "); Serial.println(WiFi.status() == WL_CONNECTED ? "CONNECTED" : "DISCONNECTED");
  Serial.print("Blynk: "); Serial.println(Blynk.connected() ? "CONNECTED" : "DISCONNECTED");
#endif
  Serial.println("===================================");
}

#ifdef ENABLE_BLYNK
unsigned long lastWiFiRetryAt = 0;
unsigned long lastBlynkRetryAt = 0;
bool wifiWasConnected = false;
bool blynkValuesInitialized = false;
int lastSentValues[11] = {-999, -999, -999, -999, -999, -999,
                          -999, -999, -999, -999, -999};
char lastSentLCD1[17] = "";
char lastSentLCD2[17] = "";

void publishBlynkState(bool force);

BLYNK_CONNECTED() {
  Serial.println("[Blynk] Cloud connected");
  publishBlynkState(true);
}

int directionValue() {
  if (lastDirection == DIR_ENTERING) return 1;
  if (lastDirection == DIR_EXITING) return 2;
  return 0;
}

int gateStatusValue() {
  switch (gateState) {
    case GATE_CLOSED: return 0;
    case GATE_OPENING: return 1;
    case GATE_OPEN: return 2;
    case GATE_CLOSING: return 3;
  }
  return 0;
}

int trafficLightValue() {
  switch (gateState) {
    case GATE_CLOSED: return 0;
    case GATE_OPENING:
    case GATE_CLOSING: return 1;
    case GATE_OPEN: return 2;
  }
  return 0;
}

void writeBlynkInt(uint8_t pin, int value) {
  switch (pin) {
    case 0:  Blynk.virtualWrite(V0, value); break;
    case 1:  Blynk.virtualWrite(V1, value); break;
    case 2:  Blynk.virtualWrite(V2, value); break;
    case 3:  Blynk.virtualWrite(V3, value); break;
    case 4:  Blynk.virtualWrite(V4, value); break;
    case 5:  Blynk.virtualWrite(V5, value); break;
    case 6:  Blynk.virtualWrite(V6, value); break;
    case 7:  Blynk.virtualWrite(V7, value); break;
    case 9:  Blynk.virtualWrite(V9, value); break;
    case 10: Blynk.virtualWrite(V10, value); break;
    case 11: Blynk.virtualWrite(V11, value); break;
  }
}

void publishBlynkState(bool force) {
  if (!Blynk.connected()) return;

  // V8 (Servo Angle) intentionally is not used.
  const int values[11] = {
    gateA.stable ? 1 : 0,       // V0 Gate Sensor A
    gateB.stable ? 1 : 0,       // V1 Gate Sensor B
    slot1.stable ? 1 : 0,       // V2 Slot 1
    slot2.stable ? 1 : 0,       // V3 Slot 2
    slot3.stable ? 1 : 0,       // V4 Slot 3
    slot4.stable ? 1 : 0,       // V5 Slot 4
    directionValue(),           // V6 Direction
    gateStatusValue(),          // V7 Gate Status
    trafficLightValue(),        // V9 Traffic Light
    getOccupiedCount(),        // V10 Occupied Count
    getAvailableCount()        // V11 Available Count
  };

  const uint8_t pins[11] = {0, 1, 2, 3, 4, 5, 6, 7, 9, 10, 11};

  for (int i = 0; i < 11; i++) {
    if (force || !blynkValuesInitialized || values[i] != lastSentValues[i]) {
      writeBlynkInt(pins[i], values[i]);
      lastSentValues[i] = values[i];
    }
  }

  char line1[17];
  char line2[17];
  buildLCDLines(line1, line2);

  if (force || strcmp(line1, lastSentLCD1) != 0) {
    Blynk.virtualWrite(V12, line1);
    strncpy(lastSentLCD1, line1, 16);
    lastSentLCD1[16] = '\0';
  }

  if (force || strcmp(line2, lastSentLCD2) != 0) {
    Blynk.virtualWrite(V13, line2);
    strncpy(lastSentLCD2, line2, 16);
    lastSentLCD2[16] = '\0';
  }

  blynkValuesInitialized = true;
}

void maintainBlynkConnection() {
  const unsigned long now = millis();

  if (WiFi.status() != WL_CONNECTED) {
    if (wifiWasConnected) {
      wifiWasConnected = false;
      Serial.println("[WiFi] Connection lost; local parking remains active");
    }

    if (now - lastWiFiRetryAt >= 15000UL) {
      lastWiFiRetryAt = now;
      Serial.println("[WiFi] Reconnecting...");
      WiFi.reconnect();
    }
    return;
  }

  if (!wifiWasConnected) {
    wifiWasConnected = true;
    Serial.print("[WiFi] Connected. IP: ");
    Serial.println(WiFi.localIP());
    Serial.print("[WiFi] RSSI: ");
    Serial.print(WiFi.RSSI());
    Serial.println(" dBm");
  }

  // Try cloud reconnect only while the gate is idle and both gate sensors are clear.
  // This avoids pausing gate-sensor sampling during a vehicle passage.
  const bool gateIdle = (gateState == GATE_CLOSED) &&
                        !gateA.stable && !gateB.stable &&
                        !passageActive;

  if (!Blynk.connected() && gateIdle &&
      now - lastBlynkRetryAt >= 10000UL) {
    lastBlynkRetryAt = now;
    Serial.println("[Blynk] Connecting to Blynk Cloud...");
    const bool connected = Blynk.connect(1000);
    if (!connected) {
      Serial.println("[Blynk] Connect attempt timed out; will retry");
    }
  }

  if (Blynk.connected()) {
    Blynk.run();
  }
}
// =====================================================
// WI-FI CSV DATA LOGGER TASK
// =====================================================
// Sends a current parking-state snapshot to the Python server on the laptop.
// This task runs separately from loop() so HTTP requests do not pause
// the main sensor/gate polling loop.
void dataLoggerTask(void* parameter) {
  const String endpoint = String("http://") + DATA_LOGGER_IP + ":" +
                          String(DATA_LOGGER_PORT) + "/log";
  unsigned long lastErrorMessageAt = 0;

  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(DATA_LOGGER_INTERVAL_MS));

    if (WiFi.status() != WL_CONNECTED) {
      continue;
    }

    // Snapshot the current states. Python adds the laptop-side timestamp.
    char payload[180];
    snprintf(
      payload,
      sizeof(payload),
      "{\"gate_a\":%d,\"gate_b\":%d,\"slot_1\":%d,\"slot_2\":%d,\"slot_3\":%d,\"slot_4\":%d,\"occupied\":%d,\"available\":%d}",
      gateA.stable ? 1 : 0,
      gateB.stable ? 1 : 0,
      slot1.stable ? 1 : 0,
      slot2.stable ? 1 : 0,
      slot3.stable ? 1 : 0,
      slot4.stable ? 1 : 0,
      getOccupiedCount(),
      getAvailableCount()
    );

    WiFiClient client;
    HTTPClient http;
    http.setConnectTimeout(300);
    http.setTimeout(300);

    if (!http.begin(client, endpoint)) {
      if (millis() - lastErrorMessageAt >= 10000UL) {
        lastErrorMessageAt = millis();
        Serial.println("[CSV LOGGER] Could not initialize HTTP connection");
      }
      continue;
    }

    http.addHeader("Content-Type", "application/json");
    const int httpCode = http.POST((uint8_t*)payload, strlen(payload));

    if (httpCode < 200 || httpCode >= 300) {
      if (millis() - lastErrorMessageAt >= 10000UL) {
        lastErrorMessageAt = millis();
        Serial.printf("[CSV LOGGER] POST failed, HTTP code: %d\n", httpCode);
      }
    }

    http.end();
  }
}

#endif // ENABLE_BLYNK

// =====================================================
// SETUP
// =====================================================

void setup() {
  Serial.begin(115200);
  delay(800);

  Serial.println();
  Serial.println("====================================");
  Serial.println(" SMART PARKING - FAST GATE VERSION");
#ifdef ENABLE_BLYNK
  Serial.println(" BLYNK ENABLED");
#else
  Serial.println(" STANDALONE - NO BLYNK / NO WIFI");
#endif
  Serial.println("====================================");

  initializeSensor(gateA);
  initializeSensor(gateB);
  initializeSensor(slot1);
  initializeSensor(slot2);
  initializeSensor(slot3);
  initializeSensor(slot4);

  pinMode(RED_PIN, OUTPUT);
  pinMode(YELLOW_PIN, OUTPUT);
  pinMode(GREEN_PIN, OUTPUT);
  setTrafficLight(true, false, false);

  Wire.begin(SDA_PIN, SCL_PIN);
  delay(250);

  const uint8_t foundAddress = findLCDAddress();
  if (foundAddress != 0) {
    lcd = new LiquidCrystal_I2C(foundAddress, 16, 2);
    lcd->init();
    lcd->backlight();
    lcd->clear();
    lcdReady = true;
    printLCDLine(0, "SMART PARKING");
    printLCDLine(1, "INITIALIZING...");
    Serial.println("[LCD] READY");
  } else {
    Serial.println("[LCD] Not found; system continues without LCD");
  }

  // Initialize servo at CLOSED position.
  parkingServo.setPeriodHertz(50);
  parkingServo.attach(SERVO_PIN, 500, 2400);
  servoAttached = true;
  parkingServo.write(SERVO_CLOSED_ANGLE);
  currentServoAngle = SERVO_CLOSED_ANGLE;
  targetServoAngle = SERVO_CLOSED_ANGLE;
  delay(500);
  parkingServo.detach();
  servoAttached = false;

  gateState = GATE_CLOSED;
  updateTrafficLight();

#ifdef ENABLE_BLYNK
  WiFi.mode(WIFI_STA);
  WiFi.begin(wifiSsid, wifiPass);
  lastWiFiRetryAt = millis();
  Blynk.config(BLYNK_AUTH_TOKEN);
  Serial.println("[WiFi] Connecting in background...");

  // Run HTTP CSV logging on Core 0, separate from the main gate-control loop.
  const BaseType_t loggerTaskCreated = xTaskCreatePinnedToCore(
    dataLoggerTask,
    "DataLogger",
    6144,
    nullptr,
    1,
    nullptr,
    0
  );

  if (loggerTaskCreated == pdPASS) {
    Serial.println("[CSV LOGGER] Wi-Fi logging task started");
  } else {
    Serial.println("[CSV LOGGER] Failed to create logging task");
  }
#endif

  Serial.println("[SYSTEM] Ready");
  Serial.print("[SYSTEM] Occupied at startup: ");
  Serial.println(getOccupiedCount());
  Serial.print("[SYSTEM] Available at startup: ");
  Serial.println(getAvailableCount());
  Serial.println("[SYSTEM] Waiting for vehicles...");
}

// =====================================================
// MAIN LOOP
// =====================================================

void loop() {
  // Poll all sensors frequently; avoid long delay() calls.
  const bool edgeA = updateSensor(gateA);
  const bool edgeB = updateSensor(gateB);

  updateSensor(slot1);
  updateSensor(slot2);
  updateSensor(slot3);
  updateSensor(slot4);

  updateGateDetection(edgeA, edgeB);
  updateServo();
  updateAutomaticGateClosing();
  updateTrafficLight();
  updateLCD();

#ifdef ENABLE_BLYNK
  maintainBlynkConnection();
  publishBlynkState(false);
#endif

  printSystemStatus();
  delay(1);
}
