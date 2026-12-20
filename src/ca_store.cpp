#include "ca_store.h"

#include <Arduino.h>
#include <mbedtls/x509_crt.h>

#include <map>

#include "ca_bundle.h"

namespace castore {

namespace {

// Only used when the SD card adds a CA; the built-in bundle stays in flash.
std::string merged;

uint16_t be16(const uint8_t* p) { return static_cast<uint16_t>(p[0] << 8 | p[1]); }
void put16(std::string& s, size_t v) {
  s += static_cast<char>(v >> 8);
  s += static_cast<char>(v & 0xFF);
}

}  // namespace

void begin(const std::string& extraPem) {
  merged.clear();
  if (extraPem.empty()) return;

  // Name -> public key. A std::map sorts by name, as the format requires.
  std::map<std::string, std::string> roots;
  const uint8_t* p = kCaBundle + 2;
  for (int i = be16(kCaBundle); i > 0; --i) {
    const size_t nameLen = be16(p), keyLen = be16(p + 2);
    const char* name = reinterpret_cast<const char*>(p + 4);
    roots[std::string(name, nameLen)] = std::string(name + nameLen, keyLen);
    p += 4 + nameLen + keyLen;
  }

  mbedtls_x509_crt crt;
  mbedtls_x509_crt_init(&crt);
  // A positive result is the number of certificates that couldn't be read.
  const int bad = mbedtls_x509_crt_parse(&crt, reinterpret_cast<const unsigned char*>(extraPem.c_str()),
                                         extraPem.size() + 1);
  int added = 0;
  if (bad >= 0) {
    for (const mbedtls_x509_crt* c = &crt; c && c->raw.p; c = c->next) {
      roots[std::string(reinterpret_cast<const char*>(c->subject_raw.p), c->subject_raw.len)] =
          std::string(reinterpret_cast<const char*>(c->pk_raw.p), c->pk_raw.len);
      ++added;
    }
  }
  mbedtls_x509_crt_free(&crt);
  Serial.printf("ca.pem: %d certificates added (result %d)\n", added, bad);
  if (!added) return;

  put16(merged, roots.size());
  for (const auto& r : roots) {
    put16(merged, r.first.size());
    put16(merged, r.second.size());
    merged += r.first;
    merged += r.second;
  }
}

const uint8_t* data() { return merged.empty() ? kCaBundle : reinterpret_cast<const uint8_t*>(merged.data()); }
size_t size() { return merged.empty() ? sizeof kCaBundle : merged.size(); }

}  // namespace castore
