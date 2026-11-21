#pragma once

#include <string>
#include <vector>

// Pure gather helper: sfv text parsing and CRC32 over byte data.
// No FTP, engine, or connection dependencies.

namespace gathersfv {

struct SfvEntry {
  std::string name;
  unsigned int crc;
};

// Standard IEEE CRC32 (reflected, poly 0xEDB88320, init and xorout 0xFFFFFFFF).
unsigned int crc32(const std::string& data);

// Parses sfv text into entries. Malformed lines (missing or non-8-digit-hex crc)
// are skipped. Comment (';') and blank lines are skipped. Extra columns are ignored.
std::vector<SfvEntry> parseSfv(const std::string& text);

}
