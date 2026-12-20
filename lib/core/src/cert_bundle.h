// ESP-IDF's certificate bundle format (v5.4 and later): trusted roots as name
// and public key, checked without parsing certificates into RAM.
//
//   uint32 offset[n]                         from the start of the bundle
//   n x { uint16 nameLen, keyLen; name; key }  sorted by name
//
// All numbers are little-endian. The first offset is also the table's size, so
// it gives n. ESP-IDF silently falls back to its own full Mozilla list when a
// bundle is malformed.
#pragma once
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>

namespace sdm {

// DER subject name -> DER public key. std::map keeps the order the format needs.
using CertRoots = std::map<std::string, std::string>;

std::string buildCertBundle(const CertRoots& roots);
// Adds the bundle's roots to `out`. False if it's malformed.
bool parseCertBundle(const uint8_t* data, size_t size, CertRoots& out);

}  // namespace sdm
