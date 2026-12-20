#pragma once
#include <string>

namespace remote {
// Converts UTF-8 to one byte per glyph for a CP437 bitmap font (M5GFX Font0 with cp437 enabled).
// Latin-1 letters map to their CP437 glyph or base letter; anything else becomes '?'.
std::string displayText(const std::string& utf8);
// First `count` code points of `utf8`. Never splits a character; a malformed byte or a
// truncated sequence counts as one unit.
std::string utf8Prefix(const std::string& utf8, size_t count);
size_t utf8Length(const std::string& utf8);
} // namespace remote
