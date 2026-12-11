/*
  Night-time Auto Fan - Arduino Uno (sensor side)

  Reads a photoresistor on A0, decides whether it is dark, and sends a plain
  text line ("ON" or "OFF") to the sensor-side ESP32 over serial.

  Wiring:
    +5V -> LDR -> A0 -> 10k -> GND        (dark = LOW reading, bright = HIGH)
    D11 (SoftwareSerial TX) -> 1k -> junction -> ESP32 GPIO19 (RX)
                               junction -> 2k (two 1k in series) -> GND
    Uno GND <-> ESP32 GND
*/

#include <SoftwareSerial.h>

// ---------- Pins ----------
const uint8_t LDR_PIN = A0;
const uint8_t LINK_RX_PIN = 12;   // not wired. On the UNO R4 WiFi, SoftwareSerial RX must be
                                  // one of 0-3, 6, 8, 11, 12, A1-A5, so 12 is used here.
const uint8_t LINK_TX_PIN = 11;   // goes through the voltage divider

// ---------- Tuning (adjust to your own readings) ----------
const int ON_BELOW  = 350;        // fan turns ON when the reading stays below this
const int OFF_ABOVE = 450;        // fan turns OFF when the reading stays above this

const unsigned long READ_INTERVAL_MS = 5000;   // sample every 5 seconds
const unsigned long HEARTBEAT_MS     = 10000;  // resend the state this often (any state)
const uint8_t       CONFIRM_READS    = 3;      // consecutive readings needed to change state

// ---------- State ----------
SoftwareSerial link(LINK_RX_PIN, LINK_TX_PIN);

bool fanOn = false;
bool firstReading = true;
uint8_t confirmCount = 0;
unsigned long lastRead = 0;
unsigned long lastSend = 0;

int readLight() {
  // Average 16 samples to smooth out noise
  long total = 0;
  for (uint8_t i = 0; i < 16; i++) {
    total += analogRead(LDR_PIN);
    delay(2);
  }
  return total / 16;
}

void sendState() {
  link.println(fanOn ? F("ON") : F("OFF"));
  Serial.print(F("Sent: "));
  Serial.println(fanOn ? F("ON") : F("OFF"));
  lastSend = millis();
}

void setup() {
  Serial.begin(9600);   // USB debugging
  link.begin(9600);     // to the sensor ESP32
  Serial.println(F("Night fan Uno starting"));
}

void loop() {
  unsigned long now = millis();

  if (now - lastRead >= READ_INTERVAL_MS || firstReading) {
    lastRead = now;
    int light = readLight();

    Serial.print(F("Light reading: "));
    Serial.print(light);
    Serial.print(F("  fan state: "));
    Serial.println(fanOn ? F("ON") : F("OFF"));

    // Decide whether the reading argues for a state change
    bool wantsChange = false;
    if (!fanOn && light < ON_BELOW)  wantsChange = true;  // dark enough to turn on
    if (fanOn  && light > OFF_ABOVE) wantsChange = true;  // bright enough to turn off

    if (wantsChange) {
      confirmCount++;
      if (confirmCount >= CONFIRM_READS) {
        fanOn = !fanOn;
        confirmCount = 0;
        sendState();
      }
    } else {
      confirmCount = 0;  // in the dead band, or agrees with the current state
    }

    if (firstReading) {
      firstReading = false;
      sendState();   // tell the fan node the starting state
    }
  }

  // Heartbeat: the fan node turns the fan off if it stops hearing from us
  if (millis() - lastSend >= HEARTBEAT_MS) {
    sendState();
  }
}
