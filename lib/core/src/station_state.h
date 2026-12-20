// Station state as reported by https://wa0rc.org/api/status (wa0rc-web src/worker.js).
#pragma once
#include <cstdint>
#include <string>

namespace sdm {

enum class StationState : uint8_t { OnAir, Degraded, OffAir, Maintenance, Unknown };

// Maps the feed's `state` string. Anything unexpected becomes Unknown;
// the caller keeps the raw text so it can be shown.
StationState parseState(const std::string& s);

// Short badge text, e.g. "ON AIR".
const char* stateLabel(StationState s);

// Badge colour as 0xRRGGBB.
uint32_t stateColor(StationState s);

// Text colour that reads well on stateColor(s).
uint32_t stateTextColor(StationState s);

}  // namespace sdm
