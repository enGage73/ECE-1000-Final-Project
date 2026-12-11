/*
  Night-time Auto Fan - Fan-side ESP32 (Heltec WiFi LoRa 32 V3)

  Receives "NF:ON" / "NF:OFF" over LoRa and drives the fan transistor.

  
  Behavior:
    - Fan ON  only if: last message said ON, a packet arrived recently, and
      the disable button has not been used to turn the fan off.
    - If no packet arrives for LINK_TIMEOUT_MS, the fan turns OFF (failsafe).
*/

#include <Arduino.h>
#include <SPI.h>
#include <RadioLib.h>

// ---------- Heltec V3 radio pins (SX1262) ----------
#define LORA_NSS   8
#define LORA_DIO1  14
#define LORA_RST   12
#define LORA_BUSY  13
#define LORA_SCK   9
#define LORA_MISO  11
#define LORA_MOSI  10
#define VEXT_CTRL  36

// ---------- Fan and button ----------
#define FAN_PIN    19
#define BUTTON_PIN 20

const unsigned long LINK_TIMEOUT_MS = 45000;   // 4 missed heartbeats (10 s each)
const unsigned long DEBOUNCE_MS     = 50;

// ---------- LoRa settings (must match the sensor node exactly) ----------
// RadioLib 8.x takes frequency and bandwidth in Hz (use the UNIT macros below)
const uint32_t FREQUENCY_HZ = RADIOLIB_UNIT_MEGA(915);
const uint32_t BANDWIDTH_HZ = RADIOLIB_UNIT_KILO(125);
const uint8_t  SPREADING    = 9;
const uint8_t  CODING_RATE  = 5;
const uint8_t  SYNC_WORD    = 0x42;
const int8_t   TX_POWER_DBM = 10;

SPIClass loraSPI(FSPI);
SX1262 radio = new Module(LORA_NSS, LORA_DIO1, LORA_RST, LORA_BUSY, loraSPI);

volatile bool packetReceived = false;

void IRAM_ATTR onPacket() {
  packetReceived = true;
}

bool fanWanted = false;      // what the sensor last asked for
bool disabled = false;       // toggled by the button
unsigned long lastPacket = 0;
bool haveSeenPacket = false;

// Button debounce
bool lastButtonReading = HIGH;
bool buttonState = HIGH;
unsigned long lastButtonChange = 0;

void haltWithError(const char* what, int code) {
  Serial.printf("%s failed, code %d\n", what, code);
  while (true) delay(1000);
}

void setup() {
  Serial.begin(115200);
  delay(500);

  pinMode(FAN_PIN, OUTPUT);
  digitalWrite(FAN_PIN, LOW);            // fan off at boot
  pinMode(BUTTON_PIN, INPUT_PULLUP);

  pinMode(VEXT_CTRL, OUTPUT);
  digitalWrite(VEXT_CTRL, LOW);

  loraSPI.begin(LORA_SCK, LORA_MISO, LORA_MOSI, LORA_NSS);

  // The Heltec V3 radio uses a 1.8 V TCXO. This must be set BEFORE begin().
  radio.tcxoVoltage = RadioLibTCXOVoltage_t::Voltage1V8;

  ConfigLoRa_t config;
  config.frequency       = FREQUENCY_HZ;
  config.bandwidth       = BANDWIDTH_HZ;
  config.spreadingFactor = SPREADING;
  config.codingRate      = CODING_RATE;
  config.syncWord        = SYNC_WORD;
  config.power           = TX_POWER_DBM;
  config.preambleLength  = 8;

  int state = radio.begin(config);
  if (state != RADIOLIB_ERR_NONE) haltWithError("radio.begin", state);

  radio.setDio2AsRfSwitch(true);   // required on the Heltec V3 (CRC is on by default)
  radio.setIrqAction(onPacket);

  state = radio.startReceive();
  if (state != RADIOLIB_ERR_NONE) haltWithError("startReceive", state);

  Serial.println("Fan node ready, listening");
}

void handlePacket() {
  String text;
  int state = radio.readData(text);
  if (state == RADIOLIB_ERR_NONE) {
    Serial.println("Received: " + text +
                   "  RSSI " + String(radio.getRSSI()) + " dBm");
    if (text == "NF:ON") {
      fanWanted = true;
      lastPacket = millis();
      haveSeenPacket = true;
    } else if (text == "NF:OFF") {
      fanWanted = false;
      lastPacket = millis();
      haveSeenPacket = true;
    }
  } else if (state == RADIOLIB_ERR_CRC_MISMATCH) {
    Serial.println("Packet had a CRC error, ignored");
  }
  radio.startReceive();   // go back to listening
}

void checkButton() {
  bool reading = digitalRead(BUTTON_PIN);
  if (reading != lastButtonReading) {
    lastButtonChange = millis();
    lastButtonReading = reading;
  }
  if (millis() - lastButtonChange > DEBOUNCE_MS && reading != buttonState) {
    buttonState = reading;
    if (buttonState == LOW) {           // pressed
      disabled = !disabled;
      Serial.println(disabled ? "Fan DISABLED by button" : "Fan re-enabled");
    }
  }
}

void updateFan() {
  bool linkOk = haveSeenPacket && (millis() - lastPacket < LINK_TIMEOUT_MS);
  bool fanOn = fanWanted && linkOk && !disabled;

  static bool lastFanOn = false;
  if (fanOn != lastFanOn) {
    Serial.println(fanOn ? "Fan ON" : "Fan OFF");
    lastFanOn = fanOn;
  }
  digitalWrite(FAN_PIN, fanOn ? HIGH : LOW);
}

void loop() {
  if (packetReceived) {
    packetReceived = false;
    handlePacket();
  }
  checkButton();
  updateFan();
}
