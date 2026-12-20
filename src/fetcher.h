// HTTPS fetches on a background task, so the UI keeps running during the TLS
// handshake. One request at a time.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

namespace fetcher {

struct Result {
  bool ok = false;
  int status = 0;          // HTTP status, or a negative client error
  std::string body;
  std::string error;       // human-readable, empty when ok
  int64_t dateEpoch = -1;  // from the Date header, -1 if absent
};

// caBundle is in ESP-IDF's certificate bundle format and must stay valid for
// the program's lifetime (see ca_store.h).
void begin(const uint8_t* caBundle, size_t caBundleSize, const char* userAgent);
bool busy();
// Starts a GET of an https:// URL with certificate checking. False if busy.
bool startGet(const std::string& url);
// Plain-HTTP request used only to read the Date header when NTP is blocked
// (the clock must be roughly right before TLS can verify certificates).
bool startTimeProbe(const std::string& httpUrl);
bool take(Result& out);  // true once per finished request

}  // namespace fetcher
