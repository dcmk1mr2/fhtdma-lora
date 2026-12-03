#pragma once
// Task watchdog: the radio task and the Arduino loop must check in at least
// every WDT_TIMEOUT_S seconds, or the board reboots (unattended nodes, balloons).
#include <Arduino.h>
#include <esp_task_wdt.h>

#define WDT_TIMEOUT_S 15  // a CW + RTTY station ID blocks the radio task for up to ~10 s (reset in between)

namespace wdt {
inline void begin() {
#if ESP_IDF_VERSION_MAJOR >= 5
  esp_task_wdt_config_t cfg = {};
  cfg.timeout_ms = WDT_TIMEOUT_S * 1000;
  cfg.idle_core_mask = 0;
  cfg.trigger_panic = true;
  if (esp_task_wdt_reconfigure(&cfg) != ESP_OK) esp_task_wdt_init(&cfg);
#else
  // Already running from boot on most Arduino builds; then this just fails harmlessly.
  esp_task_wdt_init(WDT_TIMEOUT_S, true);
#endif
}
}  // namespace wdt
