#include "ca_store.h"

#include <Arduino.h>
#include <esp_crt_bundle.h>
#include <mbedtls/x509_crt.h>

#include "ca_bundle.h"
#include "cert_bundle.h"

namespace castore {

namespace {

// Only used when the SD card adds a CA; the built-in bundle stays in flash.
std::string merged;

}  // namespace

void begin(const std::string& extraPem) {
  merged.clear();
  // ESP-IDF falls back to its full Mozilla list without a word, so say it.
  if (esp_crt_bundle_set(kCaBundle, sizeof kCaBundle) != ESP_OK) Serial.println("CA bundle: built-in list is INVALID");
  if (extraPem.empty()) return;

  sdm::CertRoots roots;
  sdm::parseCertBundle(kCaBundle, sizeof kCaBundle, roots);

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

  merged = sdm::buildCertBundle(roots);
  if (esp_crt_bundle_set(data(), size()) != ESP_OK) {
    Serial.println("ca.pem: unusable, ignored");
    merged.clear();
  }
}

const uint8_t* data() { return merged.empty() ? kCaBundle : reinterpret_cast<const uint8_t*>(merged.data()); }
size_t size() { return merged.empty() ? sizeof kCaBundle : merged.size(); }

}  // namespace castore
