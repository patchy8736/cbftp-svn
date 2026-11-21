#include "gather_sfv.h"

#include <cctype>

namespace gathersfv {

unsigned int crc32(const std::string& data) {
  unsigned int crc = 0xFFFFFFFFu;
  for (unsigned char c : data) {
    crc ^= c;
    for (int k = 0; k < 8; k++) {
      crc = (crc & 1) ? (crc >> 1) ^ 0xEDB88320u : crc >> 1;
    }
  }
  return crc ^ 0xFFFFFFFFu;
}

static bool parseHex8(const std::string& s, unsigned int& out) {
  if (s.size() != 8) return false;
  unsigned int v = 0;
  for (char c : s) {
    unsigned int d;
    if (c >= '0' && c <= '9') d = c - '0';
    else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
    else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
    else return false;
    v = (v << 4) | d;
  }
  out = v;
  return true;
}

std::vector<SfvEntry> parseSfv(const std::string& text) {
  std::vector<SfvEntry> entries;
  size_t pos = 0;
  while (pos <= text.size()) {
    size_t end = text.find('\n', pos);
    if (end == std::string::npos) end = text.size();
    std::string line = text.substr(pos, end - pos);
    pos = end + 1;

    // split on whitespace: first token is the file name, second the crc, rest ignored
    std::vector<std::string> tokens;
    size_t i = 0;
    while (i < line.size()) {
      while (i < line.size() && std::isspace(static_cast<unsigned char>(line[i]))) i++;
      size_t start = i;
      while (i < line.size() && !std::isspace(static_cast<unsigned char>(line[i]))) i++;
      if (i > start) tokens.push_back(line.substr(start, i - start));
    }

    if (tokens.empty() || tokens[0][0] == ';') continue;
    if (tokens.size() < 2) continue;

    unsigned int crc;
    if (!parseHex8(tokens[1], crc)) continue;
    entries.push_back({tokens[0], crc});
  }
  return entries;
}

}
