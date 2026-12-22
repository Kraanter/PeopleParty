#include <doctest/doctest.h>

#include <cctype>
#include <optional>
#include <string>

#include "../src/dev/scenario.h"
#include "../src/util/player_name.h"

// The name policy of docs/ui-requirements.md §2, as the /join handler applies it to the URL's name
// segment (websocket.cpp): decode once, trim, then 1–16 code points without / \ ? # % or controls

namespace {

// What the join form sends: JavaScript's encodeURIComponent (UTF-8, uppercase hex), which leaves
// A–Z a–z 0–9 - _ . ! ~ * ' ( ) as they are
std::string encode_uri_component(const std::string& name)
{
    static const char* HEX = "0123456789ABCDEF";
    static const std::string unreserved = "-_.!~*'()";
    std::string encoded;
    for (unsigned char c : name) {
        if ((c < 0x80 && std::isalnum(c)) || unreserved.find(static_cast<char>(c)) != std::string::npos) {
            encoded += static_cast<char>(c);
        } else {
            encoded += '%';
            encoded += HEX[c >> 4];
            encoded += HEX[c & 0x0F];
        }
    }
    return encoded;
}

std::optional<std::string> plain(const char* name) { return std::string(name); }

}  // namespace

TEST_CASE("percent_decode") {
    CHECK_EQ(percent_decode("Zo%C3%AB%20%F0%9F%8E%89"), plain("Zoë 🎉"));  // the spec's example
    CHECK_EQ(percent_decode("Ann"), plain("Ann"));
    CHECK_EQ(percent_decode("%2f%2F"), plain("//"));  // either case of hex, decoded once
    CHECK_EQ(percent_decode("%2541"), plain("%41"));
    CHECK_FALSE(percent_decode("100%").has_value());
    CHECK_FALSE(percent_decode("%4").has_value());
    CHECK_FALSE(percent_decode("%zz").has_value());
}

TEST_CASE("Every crowd name joins as it is typed") {
    for (const std::string& name : crowd_roster()) {
        CAPTURE(name);
        CHECK_EQ(normalize_player_name(encode_uri_component(name)), std::optional<std::string>(name));
    }
}

TEST_CASE("Name policy") {
    SUBCASE("trimmed at both ends, inner spaces kept") {
        CHECK_EQ(normalize_player_name("%20%20Ann%20B%20"), plain("Ann B"));
    }
    SUBCASE("empty or only spaces") {
        CHECK_FALSE(normalize_player_name("").has_value());
        CHECK_FALSE(normalize_player_name("%20%20%20").has_value());
    }
    SUBCASE("1 to 16 code points, an emoji counted as 1") {
        CHECK_EQ(normalize_player_name("A"), plain("A"));
        CHECK_EQ(normalize_player_name(encode_uri_component("WWWWWWWWWWWWWWWW")), plain("WWWWWWWWWWWWWWWW"));
        CHECK_FALSE(normalize_player_name(encode_uri_component("WWWWWWWWWWWWWWWWW")).has_value());
        const std::string fire16 = "🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥🔥";
        CHECK_EQ(normalize_player_name(encode_uri_component(fire16)), std::optional<std::string>(fire16));
        CHECK_FALSE(normalize_player_name(encode_uri_component(fire16 + "🔥")).has_value());
        // Trimmed before counting: 16 characters plus spaces still fit
        CHECK(normalize_player_name("%20" + encode_uri_component("WWWWWWWWWWWWWWWW") + "%20").has_value());
    }
    SUBCASE("the rejected characters") {
        for (const char* name : {"a/b", "a\\b", "a?b", "a#b", "a%b"}) {
            CAPTURE(name);
            CHECK_FALSE(normalize_player_name(encode_uri_component(name)).has_value());
        }
    }
    SUBCASE("control characters") {
        CHECK_FALSE(normalize_player_name("a%00b").has_value());
        CHECK_FALSE(normalize_player_name("a%0Ab").has_value());     // newline
        CHECK_FALSE(normalize_player_name("a%7Fb").has_value());     // DEL
        CHECK_FALSE(normalize_player_name("a%C2%85b").has_value());  // U+0085, a C1 control
        CHECK_EQ(normalize_player_name("a%C2%A0b"), plain("a b"));  // U+00A0 is not a control
    }
    SUBCASE("a malformed escape or invalid UTF-8") {
        CHECK_FALSE(normalize_player_name("Ann%").has_value());
        CHECK_FALSE(normalize_player_name("%FF").has_value());          // not UTF-8
        CHECK_FALSE(normalize_player_name("%C3").has_value());          // truncated
        CHECK_FALSE(normalize_player_name("%C0%AF").has_value());       // overlong '/'
        CHECK_FALSE(normalize_player_name("%ED%A0%80").has_value());    // a surrogate
    }
}
