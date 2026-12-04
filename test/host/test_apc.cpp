// Host test for adaptive TX power (apc.cpp). Build and run from this folder:
//   g++ -std=gnu++17 -I sim -I ../../include -I ../../src test_apc.cpp ../../src/apc.cpp -o apct && ./apct
#include "Arduino.h"
#include "../../src/settings.h"
#include "../../src/apc.h"
#include "../../src/net.h"
#include "../../src/radio.h"
#include <cmath>

Settings g_settings;
EspClass ESP;
static uint32_t g_ms = 1000;
uint32_t millis() { return g_ms; }
static int g_radioDbm = 0;
namespace radio { bool setPower(int8_t d) { if (d < 2 || d > 22) return false; g_radioDbm = d; return true; } }
namespace net {
uint8_t myAddr() { return 1; }
const char* nodeLabel(uint8_t a) { static char b[12]; snprintf(b, 12, "N%u", a); return b; }
}
static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
static void run(uint32_t ms) { for (uint32_t t = 0; t < ms; t += 100) { g_ms += 100; apc::loop(); } }

int main() {
  g_settings.powerDbm = 20;
  g_settings.apc = true;
  g_settings.apcMarginDb = 15;
  g_settings.sf = 7;
  run(2000);
  CHECK(apc::nowDbm() == 20 && g_radioDbm == 20, "no reports: full power, got %d", apc::nowDbm());

  printf("1. near node on the bench: steps down 2 dB per 30 s to the minimum\n");
  apc::onHeard(5, apc::enc(2), -50, 9);  // path loss 52 dB
  run(30000);
  CHECK(apc::nowDbm() == 18, "first step down, got %d", apc::nowDbm());
  for (int i = 0; i < 20; i++) { run(30000); apc::onHeard(5, apc::enc(2), -50, 9); }
  CHECK(apc::nowDbm() == 2, "bottom, got %d", apc::nowDbm());

  printf("2. a far node appears: up at once to loss - 123 + 15\n");
  apc::onHeard(7, apc::enc(20), -110, -4);  // signal -114, loss 134 -> need 26 -> cap 20
  run(1000);
  CHECK(apc::nowDbm() == 20, "far: cap, got %d", apc::nowDbm());
  apc::onHeard(9, apc::enc(10), -100, 3);    // loss 110 -> need 2
  g_ms += 11UL * 60 * 1000;                  // node 7 and 5 forgotten after 10 min
  apc::onHeard(8, apc::enc(14), -95, 5);     // loss 109 -> need 1 -> 2
  apc::onHeard(6, apc::enc(14), -105, 2);    // loss 119 -> need 11
  run(1000);
  int now = apc::nowDbm();
  for (int i = 0; i < 6; i++) { run(30000); apc::onHeard(6, apc::enc(14), -105, 2); apc::onHeard(8, apc::enc(14), -95, 5); }
  CHECK(apc::nowDbm() == 11, "settles at 11 dBm for loss 119, got %d (was %d)", apc::nowDbm(), now);

  printf("3. set power lowered, apc off, unknown power byte\n");
  g_settings.powerDbm = 8;
  run(1000);
  CHECK(apc::nowDbm() == 8 && g_radioDbm == 8, "capped by set power, got %d", apc::nowDbm());
  g_settings.apc = false; g_settings.powerDbm = 14;
  run(1000);
  CHECK(apc::nowDbm() == 14 && g_radioDbm == 14, "off: set power, got %d", apc::nowDbm());
  int8_t d;
  CHECK(!apc::dec(0, d) && apc::dec(apc::enc(-9), d) && d == -9, "encoding");
  g_settings.apc = true;
  apc::printStatus(*(new Print));

  printf(fails ? "%d FAILED\n" : "all apc tests passed\n", fails);
  return fails ? 1 : 0;
}
