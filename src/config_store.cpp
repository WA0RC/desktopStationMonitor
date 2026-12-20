#include "config_store.h"

#include <Arduino.h>
#include <Preferences.h>
#include <SD.h>

#include "board.h"

namespace store {

namespace {

constexpr const char* kNvsNs = "sdm";
constexpr const char* kNvsKey = "config";
constexpr size_t kMaxFile = 16 * 1024;

bool readFile(const char* path, std::string& out) {
  File f = SD.open(path, FILE_READ);
  if (!f) return false;
  const size_t n = f.size();
  if (n > kMaxFile) {
    f.close();
    return false;
  }
  out.resize(n);
  const size_t got = f.read(reinterpret_cast<uint8_t*>(&out[0]), n);
  f.close();
  out.resize(got);
  return true;
}

bool writeFileAtomic(const char* path, const std::string& data) {
  if (!SD.exists(kDir)) SD.mkdir(kDir);
  const std::string tmp = std::string(path) + ".tmp";
  File f = SD.open(tmp.c_str(), FILE_WRITE);
  if (!f) return false;
  const size_t w = f.write(reinterpret_cast<const uint8_t*>(data.data()), data.size());
  f.close();
  if (w != data.size()) return false;
  if (SD.exists(path)) SD.remove(path);
  return SD.rename(tmp.c_str(), path);
}

bool readNvs(std::string& out) {
  Preferences p;
  if (!p.begin(kNvsNs, true)) return false;
  const String s = p.getString(kNvsKey, "");
  p.end();
  if (!s.length()) return false;
  out.assign(s.c_str(), s.length());
  return true;
}

bool writeNvs(const std::string& data) {
  Preferences p;
  if (!p.begin(kNvsNs, false)) return false;
  const size_t n = p.putString(kNvsKey, data.c_str());
  p.end();
  return n == data.size();
}

}  // namespace

Source load(sdm::Config& cfg, std::vector<sdm::ConfigError>& errors) {
  std::string text;
  if (board::sdMounted()) {
    if (readFile(kConfigPath, text)) {
      std::vector<sdm::ConfigError> errs;
      if (sdm::parseConfig(text.data(), text.size(), cfg, errs)) {
        errors.insert(errors.end(), errs.begin(), errs.end());
        writeNvs(sdm::serializeConfig(cfg));
        return Source::SdCard;
      }
      // Unreadable file: keep it for the user, fall back to the NVS copy.
      errors.insert(errors.end(), errs.begin(), errs.end());
      SD.remove("/wa0rc/config.bad.json");
      SD.rename(kConfigPath, "/wa0rc/config.bad.json");
      errors.push_back({"config.json", "renamed to config.bad.json; using the last good settings"});
    }
  }
  Source src = Source::Defaults;
  if (readNvs(text)) {
    std::vector<sdm::ConfigError> errs;
    if (sdm::parseConfig(text.data(), text.size(), cfg, errs)) src = Source::Nvs;
  }
  if (board::sdMounted() && !SD.exists(kConfigPath)) {
    writeFileAtomic(kConfigPath, sdm::serializeConfig(cfg));
  }
  return src;
}

bool save(const sdm::Config& cfg, std::string& error) {
  const std::string text = sdm::serializeConfig(cfg);
  bool ok = writeNvs(text);
  if (!ok) error = "internal memory write failed";
  if (board::sdMounted() && !writeFileAtomic(kConfigPath, text)) {
    ok = false;
    error = "SD card write failed";
  }
  return ok;
}

const char* sourceText(Source s) {
  switch (s) {
    case Source::SdCard: return "SD card (/wa0rc/config.json)";
    case Source::Nvs: return "internal memory (no SD config)";
    default: return "built-in defaults";
  }
}

std::string readExtraCa() {
  std::string pem;
  if (board::sdMounted() && readFile(kCaPath, pem) && pem.find("BEGIN CERTIFICATE") != std::string::npos)
    return pem;
  return "";
}

}  // namespace store
