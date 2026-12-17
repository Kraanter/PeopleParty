#include "scenario.h"

std::string browser_path_encode(std::string_view name) {
    // The WHATWG URL parser's path percent-encode set: C0 controls, space, " # < > ? ` { }, and
    // every code point above ASCII (as its UTF-8 bytes)
    static const char* HEX = "0123456789ABCDEF";
    std::string encoded;
    for (unsigned char c : name) {
        bool encode = c <= 0x20 || c >= 0x7F || c == '"' || c == '#' || c == '<' || c == '>' || c == '?' ||
                      c == '`' || c == '{' || c == '}';
        if (encode) {
            encoded += '%';
            encoded += HEX[c >> 4];
            encoded += HEX[c & 0x0F];
        } else {
            encoded += static_cast<char>(c);
        }
    }
    return encoded;
}

const std::vector<std::string>& crowd_roster() {
    static const std::vector<std::string> roster = {
        "WWWWWWWWWWWWWWWW",                                                  // the widest Latin letter, 16×
        "🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥",  // 16 emoji
        "Maximilian Jr. 3",                                                  // 16 with spaces and a dot
        "Anne-Sophie vd B",                                                  // 16 with a hyphen
        "Jérôme Lefèvre",                                                    // accents
        "Zoë 🎉",                                                            // text and emoji
        "李小龍",                                                            // CJK
        "محمد",                                                              // right-to-left
        "O'Brien",                                                           // an apostrophe
        "Ål",                                                                // short, with an accent
        "Bo",
        "Sam",
        "Noor",
        "Daan",
        "Lotte",
        "Tim",
    };
    return roster;
}

std::vector<std::string> crowd_players(int count) {
    const std::vector<std::string>& roster = crowd_roster();
    if (count > (int)roster.size()) count = (int)roster.size();
    return {roster.begin(), roster.begin() + count};
}
