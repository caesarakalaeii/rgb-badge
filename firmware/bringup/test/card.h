// The platform's part of badge_file() for the host tests: the card is the folder sd/.
#pragma once
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include "core/badge_app.h"

static std::vector<uint32_t> card_file;  // of words, so that it begins at a multiple of 4
void badge_file_drop() { card_file.clear(); }
const char *badge_file_error() { return ""; }
const uint8_t *badge_file(const char *name, size_t &bytes) {
  badge_file_drop();
  FILE *f = fopen((std::string("sd/") + name).c_str(), "rb");
  if (!f) return nullptr;
  fseek(f, 0, SEEK_END), bytes = (size_t)ftell(f), rewind(f);
  card_file.resize(bytes / 4 + 1);
  const bool ok = fread(card_file.data(), 1, bytes, f) == bytes;
  fclose(f);
  return ok ? (const uint8_t *)card_file.data() : nullptr;
}
