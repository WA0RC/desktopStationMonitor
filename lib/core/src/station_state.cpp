#include "station_state.h"

namespace sdm {

StationState parseState(const std::string& s) {
  if (s == "on_air") return StationState::OnAir;
  if (s == "degraded") return StationState::Degraded;
  if (s == "off_air") return StationState::OffAir;
  if (s == "maintenance") return StationState::Maintenance;
  return StationState::Unknown;
}

const char* stateLabel(StationState s) {
  switch (s) {
    case StationState::OnAir: return "ON AIR";
    case StationState::Degraded: return "DEGRADED";
    case StationState::OffAir: return "OFF AIR";
    case StationState::Maintenance: return "MAINT";
    default: return "UNKNOWN";
  }
}

uint32_t stateColor(StationState s) {
  switch (s) {
    case StationState::OnAir: return 0x1E9E45;        // green
    case StationState::Degraded: return 0xE0A000;     // amber
    case StationState::OffAir: return 0xD32F2F;       // red
    case StationState::Maintenance: return 0x1F6FD1;  // blue
    default: return 0x6B6B6B;                         // grey
  }
}

uint32_t stateTextColor(StationState s) {
  return s == StationState::Degraded ? 0x111111 : 0xFFFFFF;
}

}  // namespace sdm
