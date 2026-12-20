#include "sd_status.h"

#include <cstdio>

namespace sdm {

std::string formatBytes(uint64_t b) {
  char buf[24];
  const double kb = 1024.0, mb = kb * 1024, gb = mb * 1024;
  if (b >= gb) std::snprintf(buf, sizeof buf, "%.1f GB", b / gb);
  else if (b >= mb) std::snprintf(buf, sizeof buf, "%.0f MB", b / mb);
  else std::snprintf(buf, sizeof buf, "%.0f KB", b / kb);
  return buf;
}

const char* formatTypeFor(uint64_t cardBytes) {
  return cardBytes <= 2ull * 1024 * 1024 * 1024 ? "FAT16" : "FAT32";
}

std::string formatBlockedReason(const SdStatus& s) {
  if (s.state == SdStatus::State::NoCard) return "No SD card detected.";
  if (s.firmwarePending)
    return "A firmware update (/wa0rc/firmware.bin) is waiting on this card. Restart to install it, or remove it on a "
           "computer, before formatting.";
  return "";
}

}  // namespace sdm
