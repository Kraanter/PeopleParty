#include "scenario.h"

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
