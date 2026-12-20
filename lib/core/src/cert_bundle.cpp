#include "cert_bundle.h"

namespace sdm {

namespace {

void put(std::string& s, uint32_t v, int bytes) {
  for (int i = 0; i < bytes; ++i) s += static_cast<char>(v >> (8 * i) & 0xFF);
}

uint32_t get(const uint8_t* p, int bytes) {
  uint32_t v = 0;
  for (int i = 0; i < bytes; ++i) v |= static_cast<uint32_t>(p[i]) << (8 * i);
  return v;
}

}  // namespace

std::string buildCertBundle(const CertRoots& roots) {
  std::string out;
  uint32_t offset = static_cast<uint32_t>(4 * roots.size());
  for (const auto& r : roots) {
    put(out, offset, 4);
    offset += static_cast<uint32_t>(4 + r.first.size() + r.second.size());
  }
  for (const auto& r : roots) {
    put(out, static_cast<uint32_t>(r.first.size()), 2);
    put(out, static_cast<uint32_t>(r.second.size()), 2);
    out += r.first;
    out += r.second;
  }
  return out;
}

bool parseCertBundle(const uint8_t* data, size_t size, CertRoots& out) {
  if (size < 8) return false;
  const size_t table = get(data, 4);
  if (table == 0 || table % 4 != 0 || table >= size) return false;
  size_t pos = table;
  for (size_t i = 0; i < table; i += 4) {
    if (get(data + i, 4) != pos || size - pos < 4) return false;
    const size_t nameLen = get(data + pos, 2), keyLen = get(data + pos + 2, 2);
    pos += 4;
    if (size - pos < nameLen + keyLen) return false;
    const char* name = reinterpret_cast<const char*>(data + pos);
    out[std::string(name, nameLen)] = std::string(name + nameLen, keyLen);
    pos += nameLen + keyLen;
  }
  return pos == size;
}

}  // namespace sdm
