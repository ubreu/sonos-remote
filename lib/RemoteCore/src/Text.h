#pragma once
#include <string>

namespace remote {
// Converts UTF-8 to one byte per glyph for a CP437 bitmap font (M5GFX Font0 with cp437 enabled).
// Latin-1 letters map to their CP437 glyph or base letter; anything else becomes '?'.
std::string displayText(const std::string& utf8);
} // namespace remote
