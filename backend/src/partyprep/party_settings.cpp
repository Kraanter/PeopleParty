#include "party_settings.h"

#include <algorithm>

#include "../minigames/minigame_registry.h"

PartySettings::PartySettings(bool local_env) {
    this->current_round = 0;
    this->game_finished = false;
    this->local_env = local_env;

    // fill playable minigames
    for (const MiniGameRegistration& registration : minigame_registry()) {
        if (registration.local_only && !local_env) continue;
        this->minigames.push_back({&registration});
    }

    this->number_of_rounds = minigames.size();
}

void PartySettings::ToggleMiniGame(const std::string& name, bool enabled) {
    for (MiniGameSettings& minigame : this->minigames) {
        if (name == minigame.registration->key) {
            minigame.enabled = enabled;
            return;
        }
    }
}

void PartySettings::SetNumberOfRounds(int rounds) {
    number_of_rounds = rounds;
}

bool PartySettings::AnyMiniGameEnabled() const {
    return std::any_of(minigames.begin(), minigames.end(), [](const MiniGameSettings& minigame) { return minigame.enabled; });
}
