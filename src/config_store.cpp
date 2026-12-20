#include "config_store.h"

#include <Arduino.h>
#include <Preferences.h>
#include <SD.h>

#include <cerrno>
#include <cstring>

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

bool tryWriteFile(const char* path, const std::string& data) {
  if (!SD.exists(kDir)) SD.mkdir(kDir);
  const std::string tmp = std::string(path) + ".tmp";
  File f = SD.open(tmp.c_str(), FILE_WRITE);
  if (!f) {
    Serial.printf("config: can't open %s for writing (errno %d: %s)\n", tmp.c_str(), errno, strerror(errno));
    return false;
  }
  const size_t w = f.write(reinterpret_cast<const uint8_t*>(data.data()), data.size());
  f.close();
  if (w != data.size()) return false;
  if (SD.exists(path)) SD.remove(path);
  const bool ok = SD.rename(tmp.c_str(), path);
  if (!ok) Serial.printf("config: rename %s -> %s failed\n", tmp.c_str(), path);
  return ok;
}

// The card can stop answering after boot; a fresh mount recovers it.
bool writeFileAtomic(const char* path, const std::string& data) {
  if (tryWriteFile(path, data)) return true;
  const bool mounted = board::sdRemount();
  Serial.printf("config: SD remount %s\n", mounted ? "ok, retrying the write" : "failed");
  return mounted && tryWriteFile(path, data);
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
  if (n != data.size()) Serial.printf("config: NVS write failed (%u of %u bytes)\n", (unsigned)n, (unsigned)data.size());
  return n == data.size();
}

}  // namespace

Source load(sdm::Config& cfg, std::vector<sdm::ConfigError>& errors) {
  // Internal copy first.
  sdm::Config nvsCfg = cfg;
  bool haveNvs = false;
  std::string text;
  if (readNvs(text)) {
    std::vector<sdm::ConfigError> errs;
    haveNvs = sdm::parseConfig(text.data(), text.size(), nvsCfg, errs);
  }
  Serial.printf("config: internal copy %s (rev %d)\n", haveNvs ? "found" : "none", haveNvs ? nvsCfg.rev : -1);

  if (board::sdMounted() && readFile(kConfigPath, text)) {
    sdm::Config sdCfg = cfg;
    std::vector<sdm::ConfigError> errs;
    if (sdm::parseConfig(text.data(), text.size(), sdCfg, errs)) {
      Serial.printf("config: SD copy rev %d\n", sdCfg.rev);
      // The SD file wins unless the internal copy is newer, which means an
      // SD write failed after on-screen changes. Editing the file on a PC
      // keeps its rev, so a tie goes to the SD card.
      if (haveNvs && nvsCfg.rev > sdCfg.rev) {
        cfg = nvsCfg;
        errors.push_back({"config.json", "older than internal settings (SD write failed?); rewriting it"});
        std::string err;
        save(cfg, err);
        return Source::Nvs;
      }
      errors.insert(errors.end(), errs.begin(), errs.end());
      cfg = sdCfg;
      writeNvs(sdm::serializeConfig(cfg));
      return Source::SdCard;
    }
    errors.insert(errors.end(), errs.begin(), errs.end());
    SD.remove("/wa0rc/config.bad.json");
    SD.rename(kConfigPath, "/wa0rc/config.bad.json");
    errors.push_back({"config.json", "renamed to config.bad.json; using the last good settings"});
  }
  Source src = Source::Defaults;
  if (haveNvs) {
    cfg = nvsCfg;
    src = Source::Nvs;
  }
  if (board::sdMounted() && !SD.exists(kConfigPath)) {
    if (!writeFileAtomic(kConfigPath, sdm::serializeConfig(cfg))) Serial.println("config: SD write FAILED");
  }
  return src;
}

bool save(const sdm::Config& cfgIn, std::string& error) {
  sdm::Config cfg = cfgIn;
  const std::string text = sdm::serializeConfig(cfg);
  bool ok = writeNvs(text);
  if (!ok) error = "internal memory write failed";
  if (board::sdMounted() && !writeFileAtomic(kConfigPath, text)) {
    ok = false;
    error = "SD card write failed";
  }
  Serial.printf("config: saved rev %d (%s)\n", cfg.rev, ok ? "ok" : error.c_str());
  return ok;
}

bool verifySd(const sdm::Config& cfg, std::string& error) {
  std::string text;
  if (!board::sdMounted()) {
    error = "card not mounted";
    return false;
  }
  if (!readFile(kConfigPath, text)) {
    error = "config.json missing after write";
    return false;
  }
  sdm::Config back;
  std::vector<sdm::ConfigError> errs;
  if (!sdm::parseConfig(text.data(), text.size(), back, errs)) {
    error = "config.json unreadable after write";
    return false;
  }
  if (back.rev != cfg.rev) {
    error = "config.json didn't match after write";
    return false;
  }
  return true;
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
