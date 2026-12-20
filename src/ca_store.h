// Trusted root CAs: the built-in bundle, plus any from /wa0rc/ca.pem.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

namespace castore {

// extraPem may be empty. Call once, before fetcher::begin().
void begin(const std::string& extraPem);
const uint8_t* data();
size_t size();

}  // namespace castore
