#include "Text.h"
#include <cstdint>
namespace remote {
namespace {
// CP437 byte for each code point U+00A0..U+00FF.
const unsigned char latin1[96] = {
    ' ',  0xAD, 0x9B, 0x9C, '?',  0x9D, '|',  '?',  '"',  'c',  0xA6, 0xAE, 0xAA, '-',  'r',  '-',
    0xF8, 0xF1, 0xFD, '3',  '\'', 0xE6, '?',  0xFA, ',',  '1',  0xA7, 0xAF, 0xAC, 0xAB, '?',  0xA8,
    'A',  'A',  'A',  'A',  0x8E, 0x8F, 0x92, 0x80, 'E',  0x90, 'E',  'E',  'I',  'I',  'I',  'I',
    'D',  0xA5, 'O',  'O',  'O',  'O',  0x99, 'x',  'O',  'U',  'U',  'U',  0x9A, 'Y',  '?',  0xE1,
    0x85, 0xA0, 0x83, 'a',  0x84, 0x86, 0x91, 0x87, 0x8A, 0x82, 0x88, 0x89, 0x8D, 0xA1, 0x8C, 0x8B,
    'd',  0xA4, 0x95, 0xA2, 0x93, 'o',  0x94, 0xF6, 'o',  0x97, 0xA3, 0x96, 0x81, 'y',  '?',  0x98};
void append(std::string& out, uint32_t cp) {
    if (cp == '\n' || cp == '\r' || cp == '\t')
        out += ' ';
    else if (cp < 32 || cp == 127 || (cp >= 0x80 && cp < 0xA0))
        return;
    else if (cp < 127)
        out += char(cp);
    else if (cp <= 0xFF)
        out += char(latin1[cp - 0xA0]);
    else if (cp == 0x2018 || cp == 0x2019)
        out += '\'';
    else if (cp == 0x201C || cp == 0x201D)
        out += '"';
    else if (cp == 0x2013 || cp == 0x2014)
        out += '-';
    else if (cp == 0x2026)
        out += "...";
    else
        out += '?';
}
} // namespace
std::string displayText(const std::string& utf8) {
    std::string out;
    for (size_t i = 0; i < utf8.size();) {
        unsigned char c = utf8[i++];
        int extra = c < 0x80             ? 0
                    : (c & 0xE0) == 0xC0 ? 1
                    : (c & 0xF0) == 0xE0 ? 2
                    : (c & 0xF8) == 0xF0 ? 3
                                         : -1;
        uint32_t cp = extra == 0 ? c : extra == 1 ? c & 0x1F : extra == 2 ? c & 0x0F : c & 0x07;
        bool valid = extra >= 0;
        for (int k = 0; valid && k < extra; k++) {
            if (i < utf8.size() && (static_cast<unsigned char>(utf8[i]) & 0xC0) == 0x80)
                cp = (cp << 6) | (static_cast<unsigned char>(utf8[i++]) & 0x3F);
            else
                valid = false;
        }
        if (valid && extra == 1 && cp < 0x80)
            valid = false; // overlong encoding
        if (valid)
            append(out, cp);
        else
            out += '?';
    }
    return out;
}
} // namespace remote
