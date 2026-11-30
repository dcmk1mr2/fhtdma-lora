#pragma once
// Power management chip on boards that have one (LilyGO T-Beam). On the T-Beam the
// LoRa radio and GPS are powered from PMU regulators that must be switched on first.
namespace pmu {
void begin();             // no-op on boards without a PMU
const char* name();       // "AXP192", "AXP2101", "none" or "not found"
}
