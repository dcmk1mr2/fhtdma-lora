#include "timebase.h"
#include "settings.h"
#include <esp_timer.h>

namespace timebase {

// Read from the radio task (core 0) and written from the main loop (core 1).
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static int64_t s_offset = 0;
static int64_t s_lastSyncLocal = -1;
static int64_t s_lastCorrection = 0;
// Crystal rate error against the reference, in parts per billion, learned from
// successive corrections. Between syncs the offset follows it, so the clock
// keeps time through short PPS or beacon gaps (holdover).
static int32_t s_ratePpb = 0;
static uint32_t s_rateSamples = 0;
static const int64_t STEP_US = 1000;          // bigger corrections are steps, not drift
static const int32_t RATE_LIMIT_PPB = 100000;  // 100 ppm

void begin() { reset(); }

void reset() {
  portENTER_CRITICAL(&s_mux);
  s_offset = 0;
  s_lastSyncLocal = -1;
  s_lastCorrection = 0;
  s_ratePpb = 0;
  s_rateSamples = 0;
  portEXIT_CRITICAL(&s_mux);
}

// Offset at local time `local`, following the learned rate. Call with s_mux held.
static int64_t offsetAt(int64_t local) {
  if (s_lastSyncLocal < 0 || !s_ratePpb) return s_offset;
  return s_offset + (local - s_lastSyncLocal) * (int64_t)s_ratePpb / 1000000000LL;
}

int64_t localUs() { return esp_timer_get_time(); }
int64_t toNetwork(int64_t local) {
  portENTER_CRITICAL(&s_mux);
  int64_t off = offsetAt(local);
  portEXIT_CRITICAL(&s_mux);
  return local + off;
}
int64_t nowUs() { return toNetwork(localUs()); }

static void applyOffset(int64_t newOffset, int64_t local) {
  portENTER_CRITICAL(&s_mux);
  if (s_lastSyncLocal < 0) {
    s_lastCorrection = 0;
  } else {
    int64_t corr = newOffset - offsetAt(local);  // error of the prediction
    int64_t interval = local - s_lastSyncLocal;
    s_lastCorrection = corr;
    if (corr > STEP_US || corr < -STEP_US) {
      s_ratePpb = 0;  // a step (new master, GPS reacquired): learn the rate again
      s_rateSamples = 0;
    } else if (interval >= 500000 && interval <= 120000000) {
      // Frequency-locked loop with gain 1/8: smooths PPS and beacon jitter.
      int64_t r = s_ratePpb + corr * 1000000000LL / interval / 8;
      if (r > RATE_LIMIT_PPB) r = RATE_LIMIT_PPB;
      if (r < -RATE_LIMIT_PPB) r = -RATE_LIMIT_PPB;
      s_ratePpb = (int32_t)r;
      if (s_rateSamples < 1000) s_rateSamples++;
    }
  }
  s_offset = newOffset;
  s_lastSyncLocal = local;
  portEXIT_CRITICAL(&s_mux);
}

int32_t ratePpb() { return s_ratePpb; }

void syncFromBeacon(int64_t remoteUs, int64_t local) {
  if (g_settings.timeMode != TimeMode::Bench) return;
  applyOffset(remoteUs - local, local);
}

void syncFromPps(int64_t utcUs, int64_t local) {
  if (g_settings.timeMode != TimeMode::Gps) return;
  applyOffset(utcUs - local, local);
}

uint32_t syncAgeMs() {
  portENTER_CRITICAL(&s_mux);
  int64_t last = s_lastSyncLocal;
  portEXIT_CRITICAL(&s_mux);
  if (last < 0) return UINT32_MAX;
  return (uint32_t)((localUs() - last) / 1000);
}

int64_t lastCorrectionUs() { return s_lastCorrection; }

bool synced() {
  switch (g_settings.timeMode) {
    case TimeMode::Local:
    case TimeMode::BenchMaster:
      return true;
    case TimeMode::Bench:
      return syncAgeMs() < 15000;  // beacons every SYNC_PERIOD slots (4.5 s)
    case TimeMode::Gps:
      // Once the crystal's rate is learned (about 30 PPS edges), keep slot
      // timing through PPS gaps of up to 2 minutes: a few ppm of residual error
      // is a few hundred us, well inside the G/2 = 2.5 ms budget.
      return syncAgeMs() < (s_rateSamples >= 30 ? 120000u : 3000u);
  }
  return false;
}

}  // namespace timebase
