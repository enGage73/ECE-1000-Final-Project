/*
  Night-time Auto Fan - Sensor-side ESP32 (Heltec WiFi LoRa 32 V3)

  Reads "ON" / "OFF" lines from the Uno on Serial1 and sends them over LoRa
  as "NF:ON" / "NF:OFF" using the RadioLib library.

  Wiring:
    Uno D11 -> 1k -> junction -> GPIO19 (RX), junction -> 2k -> GND
    GPIO20 (TX) unused
    Uno GND <-> ESP32 GND

  IMPORTANT: attach the LoRa antenna BEFORE powering the board. Transmitting
  without an antenna can damage the radio.

  Arduino IDE settings: board "Heltec WiFi LoRa 32(V3)", USB CDC On Boot: Disabled.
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
#define VEXT_CTRL  36   // Heltec V3 power control, LOW = on

// ---------- Link to the Uno ----------
#define UNO_RX_PIN 19
#define UNO_TX_PIN 20

// ---------- LoRa settings (must match the fan node exactly) ----------
// RadioLib 8.x takes frequency and bandwidth in Hz (use the UNIT macros below)
const uint32_t FREQUENCY_HZ = RADIOLIB_UNIT_MEGA(915);   // US ISM band
const uint32_t BANDWIDTH_HZ = RADIOLIB_UNIT_KILO(125);
const uint8_t  SPREADING    = 9;
const uint8_t  CODING_RATE  = 5;       // 4/5
const uint8_t  SYNC_WORD    = 0x42;    // private network ID; avoid 0x34 (public LoRaWAN)
const int8_t   TX_POWER_DBM = 10;

SPIClass loraSPI(FSPI);
SX1262 radio = new Module(LORA_NSS, LORA_DIO1, LORA_RST, LORA_BUSY, loraSPI);

String line;

void haltWithError(const char* what, int code) {
  Serial.printf("%s failed, code %d\n", what, code);
  while (true) delay(1000);
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial1.begin(9600, SERIAL_8N1, UNO_RX_PIN, UNO_TX_PIN);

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

  Serial.println("Sensor node ready");
}

void sendPacket(const String& text) {
  String payload = "NF:" + text;
  int state = radio.transmit(payload);
  if (state == RADIOLIB_ERR_NONE) {
    Serial.println("LoRa sent: " + payload);
  } else {
    Serial.printf("LoRa send failed, code %d\n", state);
  }
}

void loop() {
  while (Serial1.available()) {
    char c = Serial1.read();
    if (c == '\n') {
      line.trim();
      if (line == "ON" || line == "OFF") {
        sendPacket(line);
      } else if (line.length() > 0) {
        Serial.println("Ignored: " + line);
      }
      line = "";
    } else if (c != '\r' && line.length() < 16) {
      line += c;
    }
  }
}
