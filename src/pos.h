#pragma once
#include <Arduino.h>

// Position reports (PKT_POS). Each node sends its GPS position (or a fixed one,
// `set pos`) in its own slot: at least every `set posint` seconds, and sooner
// when it moves (250 m), climbs or descends (150 m) or turns (30 degrees above
// 3 m/s), but not more than once per 15 s. A report also serves as the
// keepalive in managed mode and as station ID (it carries the call sign).
//
// Payload, 37 bytes, little endian:
//   [0]  lat   int32 1e-7 deg      [4]  lon   int32 1e-7 deg
//   [8]  alt   int32 cm (MSL)      [12] time  uint32 Unix seconds of the fix (0 = unknown)
//   [16] speed uint16 cm/s         [18] course uint16 0.01 deg
//   [20] climb int16 cm/s          [22] sats  uint8
//   [23] hdop  uint8 x10           [24] flags uint8 (bit0 GPS fix, bit1 fixed position)
//   [25] batt  uint16 mV (0 = unknown)
//   [27] temp  int16 0.1 C (INT16_MIN = unknown)
//   [29] call  8 bytes ASCII, zero padded
namespace pos {

static const size_t PAYLOAD_LEN = 37;

void loop();  // main loop: watches the GPS and gets the next report ready

// Radio task: copies a ready report payload into buf (returns 0 if none is due).
// markSent() after it went out.
size_t takeReady(uint8_t* buf, size_t max);

void onPacket(uint8_t src, const uint8_t* p, size_t plen, float rssi, float snr);

void printPos(Print& out);              // `pos` command
const char* distanceLabel(uint8_t addr);  // "12.3 km" or "" (for `who`)
void forget();                          // clear the table of heard positions

}  // namespace pos
