// Config persistence: /wa0rc/config.json on the SD card, mirrored to NVS so
// the device still works with the card removed.
#pragma once
#include <string>
#include <vector>

#include "config.h"

namespace store {

enum class Source { SdCard, Nvs, Defaults };

// Load order: SD file, else NVS copy, else built-in defaults. When the card is
// present but has no config file, the current config is written there so it
// can be edited on a computer.
Source load(sdm::Config& cfg, std::vector<sdm::ConfigError>& errors);

// Writes the SD file (if a card is mounted) and the NVS copy.
bool save(const sdm::Config& cfg, std::string& error);

const char* sourceText(Source s);

// Re-reads the SD file and checks it matches `cfg` (same rev). For use after
// formatting the card.
bool verifySd(const sdm::Config& cfg, std::string& error);

// Optional extra trust anchors from /wa0rc/ca.pem (empty if none).
std::string readExtraCa();

constexpr const char* kDir = "/wa0rc";
constexpr const char* kConfigPath = "/wa0rc/config.json";
constexpr const char* kCaPath = "/wa0rc/ca.pem";
constexpr const char* kFirmwarePath = "/wa0rc/firmware.bin";

}  // namespace store
