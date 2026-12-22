#include "player_name.h"

#include <cstdint>
#include <vector>

namespace {

int hex_value(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// The code points of valid UTF-8, or none: rejects truncated sequences, stray continuation bytes,
// overlong forms, surrogates (U+D800-DFFF) and anything past U+10FFFF
std::optional<std::vector<uint32_t>> utf8_code_points(std::string_view text)
{
    std::vector<uint32_t> points;
    size_t i = 0;
    while (i < text.size()) {
        const auto lead = static_cast<unsigned char>(text[i]);
        int length;
        uint32_t point;
        uint32_t min;
        if (lead < 0x80) {
            length = 1, point = lead, min = 0;
        } else if ((lead & 0xE0) == 0xC0) {
            length = 2, point = lead & 0x1F, min = 0x80;
        } else if ((lead & 0xF0) == 0xE0) {
            length = 3, point = lead & 0x0F, min = 0x800;
        } else if ((lead & 0xF8) == 0xF0) {
            length = 4, point = lead & 0x07, min = 0x10000;
        } else {
            return std::nullopt;
        }
        if (i + length > text.size()) return std::nullopt;
        for (int k = 1; k < length; k++) {
            const auto next = static_cast<unsigned char>(text[i + k]);
            if ((next & 0xC0) != 0x80) return std::nullopt;
            point = (point << 6) | (next & 0x3F);
        }
        if (point < min || point > 0x10FFFF || (point >= 0xD800 && point <= 0xDFFF)) {
            return std::nullopt;
        }
        points.push_back(point);
        i += length;
    }
    return points;
}

bool rejected(uint32_t point)
{
    switch (point) {
    case '/':
    case '\\':
    case '?':
    case '#':
    case '%':
        return true;
    default:
        return point < 0x20 || (point >= 0x7F && point <= 0x9F);
    }
}

}  // namespace

std::optional<std::string> percent_decode(std::string_view encoded)
{
    std::string decoded;
    decoded.reserve(encoded.size());
    for (size_t i = 0; i < encoded.size(); i++) {
        if (encoded[i] != '%') {
            decoded.push_back(encoded[i]);
            continue;
        }
        if (i + 2 >= encoded.size()) return std::nullopt;
        const int high = hex_value(encoded[i + 1]);
        const int low = hex_value(encoded[i + 2]);
        if (high < 0 || low < 0) return std::nullopt;
        decoded.push_back(static_cast<char>(high * 16 + low));
        i += 2;
    }
    return decoded;
}

std::optional<std::string> normalize_player_name(std::string_view encoded)
{
    auto decoded = percent_decode(encoded);
    if (!decoded) return std::nullopt;

    std::string_view name = *decoded;
    while (!name.empty() && name.front() == ' ') name.remove_prefix(1);
    while (!name.empty() && name.back() == ' ') name.remove_suffix(1);

    auto points = utf8_code_points(name);
    if (!points || points->empty() || points->size() > PLAYER_NAME_MAX_CODE_POINTS) {
        return std::nullopt;
    }
    for (uint32_t point : *points) {
        if (rejected(point)) return std::nullopt;
    }
    return std::string(name);
}
