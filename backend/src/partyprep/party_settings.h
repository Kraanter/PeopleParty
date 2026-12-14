#ifndef Party_Settings_H
#define Party_Settings_H

#include <string>
#include <vector>
#include <iostream>

struct MiniGameRegistration;

// One minigame the host can toggle: an entry of the minigame registry
struct MiniGameSettings {
    const MiniGameRegistration* registration;  // never null
    bool enabled = true;
};


class PartySettings {
public:
    PartySettings() : PartySettings(false) {};
    // Lists every registered minigame; local_only ones only when the host is on localhost
    PartySettings(bool local_env);
    // Ignored for a key that isn't listed
    void ToggleMiniGame(const std::string& name, bool enabled);
    void SetNumberOfRounds(int rounds);
    bool AnyMiniGameEnabled() const;
public:
    int number_of_rounds; // 0 = infinite
    int current_round;
    bool game_finished;
    std::vector<MiniGameSettings> minigames; // in registry order
    bool local_env;
};

#endif  // Party_Settings_H
