#pragma once
#include <Arduino.h>

namespace gps {

void begin();
void loop();
void printStatus(Print& out);

bool hasFix();

struct Summary {
  bool data;        // NMEA arriving in the last 3 s
  bool fix;
  uint32_t sats;
  bool timeValid;
  uint8_t hour, minute, second;
  bool ppsRecent;   // PPS edge in the last 2 s
};
Summary summary();

// Latest position fix (main loop only; TinyGPS++ isn't thread safe).
struct Fix {
  bool valid;         // location updated in the last 3 s
  double lat, lon;    // degrees
  float altM;         // metres above mean sea level
  float speedMps;
  float courseDeg;
  float hdop;
  uint8_t sats;
  uint32_t unixTime;  // 0 if date/time not known
};
Fix fix();
uint32_t ppsCount();
bool powerSaving();  // GPS told to use its power save mode (set powersave, time mode not gps)

}  // namespace gps
