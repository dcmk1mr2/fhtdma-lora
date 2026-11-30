#include "pmu.h"
#include "config.h"
#include <Arduino.h>

#if defined(BOARD_TBEAM)
#include <Wire.h>

namespace pmu {

static const uint8_t ADDR = 0x34;  // AXP192 and AXP2101 share the address
static const char* s_name = "not found";

static int readReg(uint8_t r) {
  Wire.beginTransmission(ADDR);
  Wire.write(r);
  if (Wire.endTransmission(false) != 0) return -1;
  if (Wire.requestFrom((int)ADDR, 1) != 1) return -1;
  return Wire.read();
}

static void writeReg(uint8_t r, uint8_t v) {
  Wire.beginTransmission(ADDR);
  Wire.write(r);
  Wire.write(v);
  Wire.endTransmission();
}

void begin() {
  Wire.begin(PIN_OLED_SDA, PIN_OLED_SCL);  // PMU and OLED share this I2C bus
  int id = readReg(0x03);
  if (id == 0x03) {
    // AXP192 (T-Beam v1.0/v1.1): LDO2 = LoRa, LDO3 = GPS, DCDC1 = OLED/3V3 header,
    // DCDC3 = ESP32 (keep it on). Both LDOs to 3.3 V, then enable.
    s_name = "AXP192";
    writeReg(0x28, 0xFF);                       // LDO2 and LDO3 = 3.3 V
    int en = readReg(0x12);
    if (en >= 0) writeReg(0x12, (uint8_t)en | 0x4D);  // DCDC1, LDO2, LDO3, EXTEN on
  } else if (id == 0x4A) {
    // AXP2101 (T-Beam v1.2): ALDO2 = LoRa, ALDO3 = GPS. 3.3 V = (3300 - 500) / 100.
    s_name = "AXP2101";
    writeReg(0x93, 28);                         // ALDO2 3.3 V
    writeReg(0x94, 28);                         // ALDO3 3.3 V
    int en = readReg(0x90);
    if (en >= 0) writeReg(0x90, (uint8_t)en | 0x06);  // ALDO2 and ALDO3 on
  } else {
    Serial.printf("PMU not found (id %d): LoRa and GPS may be unpowered\r\n", id);
    return;
  }
  delay(50);  // let the radio and GPS supplies settle
}

const char* name() { return s_name; }

}  // namespace pmu

#else
namespace pmu {
void begin() {}
const char* name() { return "none"; }
}  // namespace pmu
#endif
