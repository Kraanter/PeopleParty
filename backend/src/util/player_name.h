#ifndef PEOPLEPARTY_BACKEND_PLAYER_NAME_H
#define PEOPLEPARTY_BACKEND_PLAYER_NAME_H

#include <optional>
#include <string>
#include <string_view>

// The player name policy (docs/ui-requirements.md §2). A join URL carries the name percent-encoded
// (the form sends encodeURIComponent(name)); the backend decodes it once, validates it, and from then
// on stores and sends the plain UTF-8 name.

// Decodes every %XX escape once. None on a malformed escape (a '%' not followed by two hex digits).
std::optional<std::string> percent_decode(std::string_view encoded);

// The plain name a join URL's name segment stands for, or none when the policy rejects it:
// - it must decode (percent_decode) to valid UTF-8 (no overlong forms, no surrogates);
// - leading and trailing spaces are trimmed;
// - 1 to 16 characters, counted as Unicode code points (so an emoji counts as 1);
// - none of / \ ? # %, and no control character (U+0000-001F, U+007F, U+0080-009F).
std::optional<std::string> normalize_player_name(std::string_view encoded);

constexpr int PLAYER_NAME_MAX_CODE_POINTS = 16;

#endif  // PEOPLEPARTY_BACKEND_PLAYER_NAME_H
