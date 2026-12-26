// Device configuration: /wa0rc/config.json on the SD card (mirrored to NVS).
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "feed.h"
#include "schedule.h"
#include "touch_cal.h"

namespace sdm {

struct WifiNet {
  std::string ssid;
  std::string password;  // empty = open network
};

struct DisplayCfg {
  int rotation = 1;     // 0..3, LovyanGFX convention; 1 = landscape
  int brightness = 200; // 1..255 while the schedule says on
  bool invert = false;  // panel colour inversion (some CYD batches need it)
  bool bgr = false;     // swap red/blue (some CYD batches need it)
  // Image-retention care (see screen_care.h).
  int saverMinutes = 30;          // screensaver after this many quiet minutes; 0 = off, else 5..240
  int saverSeconds = 60;          // how long it runs, 10..600
  std::string saverStyle = "cycle";  // cycle, bounce, stars, mystify
  int refreshMinutes = 15;        // colour cycle in the dark before the panel sleeps, 0..120
};

// Screensaver styles in the order "cycle" goes through them.
extern const char* const kSaverStyles[3];
// Index into kSaverStyles for a config value and the n-th saver of the day.
int saverStyleIndex(const std::string& style, uint32_t n);

struct Config {
  int rev = 0;  // save counter: picks the newer of the SD and internal copies
  std::vector<WifiNet> wifi;  // priority order, first = preferred
  std::string feedUrl = "https://wa0rc.org/api/status";
  int pollSeconds = 60;   // 30..3600
  int staleSeconds = 600; // NO DATA after this long without fresh data
  std::string timezone = "CST6CDT,M3.2.0,M11.1.0";  // POSIX TZ
  Schedule schedule;
  DisplayCfg display;
  TouchCal touch;
  std::vector<StationName> stations{
      {"WA0RC-B", "D-STAR"}, {"KD0JWD", "DMR"}, {"KD0JWD-5", "APRS iGate"}};
};

struct ConfigError {
  std::string field;
  std::string message;
};

// Parses JSON over the defaults in `cfg`. Fields that are missing keep their
// default; fields that are invalid keep their default and add an error.
// Returns false only when the document itself can't be parsed (cfg untouched).
bool parseConfig(const char* json, size_t len, Config& cfg, std::vector<ConfigError>& errors);

// Which copy to load when the SD card has a valid file. The SD file wins unless
// the internal copy is newer, which means an SD write failed after on-screen
// changes. Editing the file on a PC keeps its rev, so a tie goes to the SD card.
inline bool preferInternal(bool haveInternal, const Config& internal, const Config& sd) {
  return haveInternal && internal.rev > sd.rev;
}

// Pretty-printed JSON with every field.
std::string serializeConfig(const Config& cfg);

// Adds or updates a network and moves it to the top of the priority list.
void upsertWifi(Config& cfg, const std::string& ssid, const std::string& password);
// Returns true if a network was removed.
bool forgetWifi(Config& cfg, const std::string& ssid);

}  // namespace sdm
