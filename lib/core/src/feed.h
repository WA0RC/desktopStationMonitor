// Parser for the WA0RC status feed:
// {"generated_at":"2026-12-20T03:39:52.185Z",
//  "stations":{"WA0RC-B":{"state":"on_air","detail":"...","dashboard":"https://...",
//    "info":[{"label":"Internet gateway","value":"Online"},
//            {"label":"Last key-up","at":"2026-12-19T00:38:00Z"}]}, ...}}
// "info" and "reason" are optional.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "station_state.h"

namespace sdm {

// One extra line for the detail screen: text, or a time shown as an age.
struct StationInfo {
  std::string label;
  std::string value;
  int64_t at = -1;  // epoch seconds; -1 = use `value`
};

struct Station {
  std::string call;      // feed key, e.g. "WA0RC-B"
  std::string label;     // display mode label from config, e.g. "D-STAR" (may be empty)
  std::string rawState;  // feed text, shown when state is Unknown
  std::string detail;
  std::string reason;     // why the status is unavailable (may be empty)
  std::string dashboard;  // public status page, http(s) only (may be empty)
  std::vector<StationInfo> info;
  StationState state = StationState::Unknown;
};

// Limits, so a feed mistake can't eat the heap.
constexpr size_t kMaxInfo = 8;
constexpr size_t kMaxInfoLabel = 32;
constexpr size_t kMaxInfoValue = 64;
constexpr size_t kMaxDashboard = 128;

struct Feed {
  int64_t generatedAt = -1;  // epoch seconds, -1 if missing/unparseable
  std::vector<Station> stations;
};

// Parses `json` into `out`. Returns false (and sets `err`) when the document
// isn't a usable feed. Stations keep the feed's order.
bool parseFeed(const char* json, size_t len, Feed& out, std::string& err);

// ISO 8601 UTC/offset timestamp ("2026-12-20T03:39:52.185Z", "...+00:00")
// to epoch seconds; -1 on error.
int64_t parseIso8601(const char* s);

int64_t epochFromUtc(int year, int month, int day, int hour, int min, int sec);
// Before this the clock hasn't been set.
constexpr int64_t kClockValidAfter = 1735689600;  // 2025-01-01
// Why a certificate's dates rule it out now; nullptr if they don't. An unset
// clock can't tell, so it never rules one out.
const char* certDateError(int64_t validFrom, int64_t validTo, int64_t now);

// HTTP Date header ("Sun, 20 Dec 2026 04:10:00 GMT", RFC 7231 IMF-fixdate)
// to epoch seconds; -1 on error. Used to set the clock when NTP is blocked.
int64_t parseHttpDate(const char* s);

struct StationName {
  std::string call;
  std::string label;
};

// Orders stations by `names` (configured calls first, in config order, with
// their labels); stations not in `names` follow in feed order.
void applyStationNames(Feed& feed, const std::vector<StationName>& names);

}  // namespace sdm
