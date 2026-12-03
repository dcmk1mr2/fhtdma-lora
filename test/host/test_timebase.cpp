// Host test for the clock discipline in timebase.cpp: a local crystal 23 ppm
// fast, PPS edges with +-8 us jitter, then a 100 s PPS gap (holdover), then a
// glitch reading. Build and run from this folder:
//   g++ -std=gnu++17 -I tb -I sim -I ../../include -I ../../src test_timebase.cpp ../../src/timebase.cpp -o tbt && ./tbt
#include "Arduino.h"
#include "../../src/settings.h"
#include "../../src/timebase.h"
#include <cstdio>
#include <cstdlib>
#include <cmath>

int64_t g_localUs = 0;
Settings g_settings;
uint32_t millis() { return (uint32_t)(g_localUs / 1000); }

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

// True time t (us) -> local clock reading: 23 ppm fast, arbitrary start.
static const double PPM = 23.0;
static int64_t localAt(int64_t t) { return 5000000 + t + (int64_t)(t * PPM * 1e-6); }

int main() {
  g_settings.timeMode = TimeMode::Gps;
  timebase::reset();
  srand(3);
  const int64_t UTC0 = 1764000000LL * 1000000LL;
  int64_t maxJump = 0, prevNet = 0, worstErr = 0;
  bool first = true;
  // 120 s with PPS, then 100 s without, then PPS again.
  for (int64_t t = 0; t <= 240000000; t += 10000) {  // 10 ms steps
    bool pps = (t % 1000000 == 0) && !(t > 120000000 && t < 220000000);
    g_localUs = localAt(t);
    if (pps) {
      int64_t jitter = rand() % 17 - 8;
      timebase::syncFromPps(UTC0 + t, localAt(t) + jitter);
    }
    if (t == 230000000) timebase::syncFromPps(UTC0 + t + 40000, localAt(t));  // one bad reading (40 ms off)
    int64_t net = timebase::nowUs();
    if (!first) {
      int64_t step = net - prevNet - 10000;  // should advance 10 ms per step
      if (llabs(step) > llabs(maxJump)) maxJump = step;
    }
    first = false;
    prevNet = net;
    int64_t err = net - (UTC0 + t);
    if (t > 30000000 && llabs(err) > llabs(worstErr)) worstErr = err;
    if (t == 119000000) printf("locked:   rate %+.2f ppm (true %+.2f), error %+lld us, quality %s\n", timebase::ratePpb() / 1000.0,
                               -PPM, (long long)err, timebase::qualityName(timebase::quality()));
    if (t == 219000000) {
      printf("holdover: after 99 s without PPS, error %+lld us, synced %d, quality %s\n", (long long)err,
             timebase::synced(), timebase::qualityName(timebase::quality()));
      CHECK(timebase::synced(), "should still be synced in holdover");
      CHECK(llabs(err) < 500, "holdover error %lld us too big", (long long)err);
    }
  }
  printf("largest jump between 10 ms steps: %+lld us; worst error after 30 s: %+lld us; steps %u\n", (long long)maxJump,
         (long long)worstErr, timebase::stepCount());
  CHECK(llabs(maxJump) < 100, "time jumped %lld us", (long long)maxJump);
  CHECK(llabs(worstErr) < 500, "error %lld us", (long long)worstErr);
  CHECK(timebase::stepCount() == 0, "glitch caused a step");
  printf("%s\n", fails ? "FAILED" : "ALL PASSED");
  return fails ? 1 : 0;
}
