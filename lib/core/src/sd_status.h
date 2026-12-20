// SD card status as shown on the Settings -> SD card screen.
#pragma once
#include <cstdint>
#include <string>

namespace sdm {

struct SdStatus {
  enum class State : uint8_t { NoCard, Unreadable, Mounted };
  State state = State::NoCard;
  std::string cardType;    // "SDHC", "SD", "MMC"
  std::string fs;          // "FAT32", "FAT16", ... ; empty when unreadable
  uint64_t cardBytes = 0;  // raw card capacity
  uint64_t totalBytes = 0; // filesystem size
  uint64_t usedBytes = 0;
  int entries = 0;         // files + folders (capped)
  bool entriesCapped = false;
  bool hasConfig = false;
  bool firmwarePending = false;  // /wa0rc/firmware.bin waiting to be flashed
};

// "14.8 GB", "512 MB", "900 KB"
std::string formatBytes(uint64_t bytes);

// Format choice for a card of this size: FAT16 up to 2 GB, FAT32 above.
const char* formatTypeFor(uint64_t cardBytes);

// Why formatting isn't allowed right now, or empty if it is.
std::string formatBlockedReason(const SdStatus& s);

}  // namespace sdm
