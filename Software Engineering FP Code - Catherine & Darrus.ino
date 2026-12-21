// Smart Construction Site Coordination System
// FR-01: the conveyor never starts if the destination zone is occupied or the ultrasonic reading is invalid.
// Library needed: "LiquidCrystal I2C" (Frank de Brabander)

#include <Wire.h>
#include <LiquidCrystal_I2C.h>

// ---------- Pins ----------
const int PIN_BTN_DELIVER = 2;
const int PIN_BTN_REMOVE  = 3;
const int PIN_TRIG        = 4;
const int PIN_ECHO        = 5;
const int PIN_IR          = 6;
const int PIN_LED_RED     = 7;
const int PIN_LED_GREEN   = 8;
const int PIN_BUZZER      = 9;
const int PIN_MOTOR_A     = 10;   // L9110 A-1A  (DRV8833 IN1)
const int PIN_MOTOR_B     = 11;   // L9110 A-1B  (DRV8833 IN2)

// ---------- Settings ----------
const int  OCCUPIED_BELOW_CM = 15;      // closer than this = zone occupied
const int  MOTOR_SPEED       = 180;     // 0-255
const unsigned long MOTOR_TIMEOUT_MS = 10000;
const unsigned long HOLD_TIME_MS     = 2000;
const unsigned long ZONE_RECHECK_MS  = 500;
const unsigned long BLOCK_WAIT_MS    = 5000;   // wait before re-checking a blockage
const unsigned long DEBOUNCE_MS      = 50;
const unsigned long BEEP_MS          = 300;
const int  MAX_STOCK = 99;

const int IR_DETECTED = LOW;            // IR module output goes LOW when it sees something
const int BUZZER_ON   = LOW;            // active-low buzzer module
const int BUZZER_OFF  = HIGH;

// ---------- States and zone results ----------
const int IDLE    = 0;
const int RUNNING = 1;
const int HOLD    = 2;
const int BLOCKED = 3;   // belt stopped, waiting to re-check

const int ZONE_CLEAR    = 0;
const int ZONE_OCCUPIED = 1;
const int ZONE_INVALID  = 2;

// ---------- Variables ----------
LiquidCrystal_I2C *lcd = NULL;

int state = IDLE;
int stock = 0;

unsigned long motorStartTime = 0;
unsigned long lastZoneCheck  = 0;
unsigned long holdUntil      = 0;
unsigned long recheckAt      = 0;
unsigned long buzzerOffAt    = 0;

// buttons: index 0 = deliver, 1 = remove
const int btnPins[2] = {PIN_BTN_DELIVER, PIN_BTN_REMOVE};
int btnLast[2]   = {HIGH, HIGH};
int btnStable[2] = {HIGH, HIGH};
unsigned long btnChange[2] = {0, 0};

// ---------- LCD helpers ----------
void showLine(int row, const char *text) {
  if (lcd == NULL) return;
  lcd->setCursor(0, row);
  int n = 0;
  while (text[n] != '\0' && n < 16) {
    lcd->print(text[n]);
    n++;
  }
  while (n < 16) {
    lcd->print(' ');
    n++;
  }
}

void showStock() {
  char buf[17];
  snprintf(buf, sizeof(buf), "Stock: %d", stock);
  showLine(1, buf);
}

void showStatus(const char *text) {
  showLine(0, text);
  showStock();
}

void setupLcd() {
  Wire.begin();
  byte address = 0;
  Wire.beginTransmission(0x27);
  if (Wire.endTransmission() == 0) address = 0x27;
  else {
    Wire.beginTransmission(0x3F);
    if (Wire.endTransmission() == 0) address = 0x3F;
  }
  if (address == 0) {
    Serial.println(F("LCD not found (check SDA=A4, SCL=A5, VCC, GND)"));
    return;
  }
  lcd = new LiquidCrystal_I2C(address, 16, 2);
  lcd->init();
  lcd->backlight();
  lcd->clear();
  Serial.print(F("LCD found at 0x"));
  Serial.println(address, HEX);
}

// ---------- LEDs and buzzer ----------
void setLeds(bool green, bool red) {
  digitalWrite(PIN_LED_GREEN, green ? HIGH : LOW);
  digitalWrite(PIN_LED_RED,   red   ? HIGH : LOW);
}

void beep() {
  digitalWrite(PIN_BUZZER, BUZZER_ON);
  buzzerOffAt = millis() + BEEP_MS;
}

// ---------- Motor ----------
void startMotor() {
  digitalWrite(PIN_MOTOR_B, LOW);
  analogWrite(PIN_MOTOR_A, MOTOR_SPEED);
}

void stopMotor() {
  digitalWrite(PIN_MOTOR_A, LOW);
  digitalWrite(PIN_MOTOR_B, LOW);
}

// ---------- Ultrasonic (median of 5 readings) ----------
int readDistanceOnce() {
  digitalWrite(PIN_TRIG, LOW);
  delayMicroseconds(2);
  digitalWrite(PIN_TRIG, HIGH);
  delayMicroseconds(10);
  digitalWrite(PIN_TRIG, LOW);
  unsigned long duration = pulseIn(PIN_ECHO, HIGH, 30000UL);
  if (duration == 0) return -1;                 // no echo
  int cm = (int)(duration * 0.034 / 2);
  if (cm < 2 || cm > 400) return -1;            // outside sensor range
  return cm;
}

int checkZone() {
  int values[5];
  int count = 0;
  for (int i = 0; i < 5; i++) {
    int d = readDistanceOnce();
    if (d > 0) {
      values[count] = d;
      count++;
    }
    delay(30);
  }
  if (count < 3) {
    Serial.println(F("Zone: INVALID (too few good readings)"));
    return ZONE_INVALID;
  }
  // sort the valid readings, take the middle one
  for (int i = 0; i < count - 1; i++) {
    for (int j = i + 1; j < count; j++) {
      if (values[j] < values[i]) {
        int t = values[i];
        values[i] = values[j];
        values[j] = t;
      }
    }
  }
  int median = values[count / 2];
  Serial.print(F("Distance cm: "));
  Serial.println(median);
  if (median < OCCUPIED_BELOW_CM) return ZONE_OCCUPIED;
  return ZONE_CLEAR;
}

// ---------- Messages ----------
void holdMessage(const char *text, bool warn) {
  state = HOLD;
  holdUntil = millis() + HOLD_TIME_MS;
  showStatus(text);
  setLeds(!warn, warn);
  if (warn) beep();
  Serial.println(text);
}

// ---------- Buttons ----------
bool wasPressed(int i) {
  int reading = digitalRead(btnPins[i]);
  if (reading != btnLast[i]) {
    btnChange[i] = millis();
    btnLast[i] = reading;
  }
  if ((millis() - btnChange[i]) > DEBOUNCE_MS && reading != btnStable[i]) {
    btnStable[i] = reading;
    if (btnStable[i] == LOW) return true;       // INPUT_PULLUP: pressed = LOW
  }
  return false;
}

// ---------- Actions ----------
void startDelivery() {
  if (digitalRead(PIN_IR) == IR_DETECTED) {
    holdMessage("END NOT CLEAR", true);
    return;
  }
  int zone = checkZone();
  if (zone == ZONE_OCCUPIED) {
    holdMessage("ZONE OCCUPIED", true);
    return;
  }
  if (zone == ZONE_INVALID) {
    holdMessage("SENSOR INVALID", true);
    return;
  }
  startMotor();
  state = RUNNING;
  motorStartTime = millis();
  lastZoneCheck = millis();
  showStatus("RUNNING");
  setLeds(true, false);
  Serial.println(F("Conveyor started"));
}

void removeStock() {
  if (stock > 0) {
    stock--;
    holdMessage("STOCK REMOVED", false);
  } else {
    holdMessage("STOCK EMPTY", true);
  }
}

void runningTick() {
  // 1) package reached the end
  if (digitalRead(PIN_IR) == IR_DETECTED) {
    stopMotor();
    if (stock < MAX_STOCK) stock++;
    holdMessage("DELIVERED", false);
    return;
  }
  // 2) motor timeout
  if (millis() - motorStartTime > MOTOR_TIMEOUT_MS) {
    stopMotor();
    holdMessage("TIMEOUT", true);
    return;
  }
  // 3) re-check the zone while running
  if (millis() - lastZoneCheck >= ZONE_RECHECK_MS) {
    lastZoneCheck = millis();
    if (checkZone() != ZONE_CLEAR) {
      stopMotor();
      state = BLOCKED;
      recheckAt = millis() + BLOCK_WAIT_MS;
      showStatus("ZONE BLOCKED");
      setLeds(false, true);
      beep();
      Serial.println(F("Zone blocked - re-check in 5 s"));
    }
  }
}

// belt is stopped; every 5 s check the zone again until it is clear
void blockedTick() {
  if (millis() < recheckAt) return;

  showStatus("RECHECKING...");
  Serial.println(F("Re-checking zone"));
  delay(1000);                                  // keep the message visible
  int zone = checkZone();

  if (zone == ZONE_CLEAR) {                     // clear: green light, run again
    startMotor();
    state = RUNNING;
    motorStartTime = millis();
    lastZoneCheck = millis();
    showStatus("CLEAR - RUNNING");
    setLeds(true, false);
    Serial.println(F("Zone clear - conveyor resumed"));
  } else {                                      // still blocked: red light, buzzer, stay stopped
    showStatus("STILL BLOCKED");                // state stays BLOCKED, so it re-checks again
    setLeds(false, true);
    beep();
    recheckAt = millis() + BLOCK_WAIT_MS;       // wait 5 s, then re-check again
    Serial.println(F("Still blocked - re-check again in 5 s"));
  }
}

// ---------- Setup and loop ----------
void setup() {
  digitalWrite(PIN_BUZZER, BUZZER_OFF);         // keep buzzer silent at start
  pinMode(PIN_BUZZER, OUTPUT);

  pinMode(PIN_BTN_DELIVER, INPUT_PULLUP);
  pinMode(PIN_BTN_REMOVE, INPUT_PULLUP);
  pinMode(PIN_TRIG, OUTPUT);
  pinMode(PIN_ECHO, INPUT);
  pinMode(PIN_IR, INPUT);
  pinMode(PIN_LED_RED, OUTPUT);
  pinMode(PIN_LED_GREEN, OUTPUT);
  pinMode(PIN_MOTOR_A, OUTPUT);
  pinMode(PIN_MOTOR_B, OUTPUT);
  stopMotor();

  Serial.begin(9600);
  setupLcd();

  showStatus("READY");
  setLeds(true, false);
  Serial.println(F("System ready"));
}

void loop() {
  // turn the buzzer off after a short beep
  if (buzzerOffAt != 0 && millis() >= buzzerOffAt) {
    digitalWrite(PIN_BUZZER, BUZZER_OFF);
    buzzerOffAt = 0;
  }

  bool deliverPressed = wasPressed(0);
  bool removePressed  = wasPressed(1);

  if (state == IDLE) {
    if (deliverPressed) startDelivery();
    else if (removePressed) removeStock();
  }
  else if (state == RUNNING) {
    runningTick();
  }
  else if (state == BLOCKED) {
    blockedTick();
  }
  else if (state == HOLD) {
    if (removePressed) removeStock();
    if (state == HOLD && millis() >= holdUntil) {
      state = IDLE;
      showStatus("READY");
      setLeds(true, false);
    }
  }
}