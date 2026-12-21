#ifndef PEOPLEPARTY_BACKEND_TEST_PARTY_H
#define PEOPLEPARTY_BACKEND_TEST_PARTY_H

#include <doctest/doctest.h>

#include <chrono>
#include <string>
#include <utility>
#include <vector>

#include "../src/game.h"
#include "../src/minigames/minigame_registry.h"
#include "../src/party.h"
#include "../src/util/flatbuffer/flatbuffer_message_builder.h"
#include "../src/util/game_loop.h"
#include "../src/util/globals.h"

// A party with socket-less clients (their sends are no-ops), run on virtual time: step() drives
// GameLoop::run_due, and input sent between steps happens at the same virtual time.
class TestParty {
public:
    // A host plus `player_count` players; only `only_game` is enabled, for `rounds` rounds
    TestParty(int player_count, const std::string& only_game, int rounds) {
        now = GameLoop::Clock::now();
        GameLoop::set_test_now(now);

        party = party_repository.CreateParty(true);
        party_id = party->party_id;
        for (MiniGameSettings& setting : party->settings->minigames) {
            setting.enabled = only_game == setting.registration->key;
        }
        party->settings->SetNumberOfRounds(rounds);

        // In the server's order: the host creates the party and its game, then players join
        host = client_repository.CreateClient("HOST", party);
        host->isHost = true;
        party->host = host;
        party->start_game();
        for (int i = 0; i < player_count; i++) {
            players.push_back(client_repository.CreateClient("bot" + std::to_string(i + 1), party));
        }
    }

    // Ends the party the way a host leaving does
    ~TestParty() {
        party->stop_game();
        party_repository.RemoveParty(party_id);
        GameLoop::clear_test_now();
    }

    Game* game() const { return party->game; }
    GameState* state() const { return party->game->current_state(); }

    // One loop wake, `ms` of virtual time later
    void step(int ms = LOOP_RESOLUTION) {
        now += std::chrono::milliseconds(ms);
        GameLoop::set_test_now(now);
        GameLoop::run_due(now);
    }

    // Steps until `done()` holds, for at most `max_ms` of virtual time
    template <typename Done>
    bool run_until(Done done, int max_ms) {
        for (int elapsed = 0; elapsed < max_ms; elapsed += LOOP_RESOLUTION) {
            if (done()) return true;
            step();
        }
        return done();
    }

    void run_for(int ms) {
        for (int elapsed = 0; elapsed < ms; elapsed += LOOP_RESOLUTION) step();
    }

    // Delivers a finished Message (bytes) from `from`, like a socket message
    void send(Client* from, const std::string& bytes) {
        game()->process_input(GetMessage(bytes.data()), from);
    }

    static std::string start_game_message() {
        flatbuffers::FlatBufferBuilder builder;
        auto start = CreatePartyPrepHostStartGamePayload(builder, true);
        auto payload = CreatePartyPrepPayloadType(builder, PartyPrepType_PartyPrepHostStartGame,
                                                  PartyPrepPayload_PartyPrepHostStartGamePayload, start.Union());
        return finish_message(builder, MessageType_PartyPrep, Payload_PartyPrepPayloadType, payload.Union(), nullptr);
    }

    static std::string leaderboard_skip_message() {
        flatbuffers::FlatBufferBuilder builder;
        auto skip = CreateLeaderboardHostSkipPayload(builder, true);
        auto payload = CreateLeaderboardPayloadType(builder, LeaderboardType_LeaderboardHostSkip,
                                                    LeaderboardPayload_LeaderboardHostSkipPayload, skip.Union());
        return finish_message(builder, MessageType_Leaderboard, Payload_LeaderboardPayloadType, payload.Union(), nullptr);
    }

    static std::string pause_message(bool pause) {
        return FlatbufferMessageBuilder::buildPauseMessage(pause);
    }

    Party* party;
    int party_id;
    Client* host;
    std::vector<Client*> players;
    GameLoop::Clock::time_point now;
};

template <typename T>
bool state_is(GameState* state) {
    return dynamic_cast<T*>(state) != nullptr;
}

// The screen the party shows: the state, and a minigame's stage
inline std::string screen_of(GameState* state) {
    if (state_is<PartyPrep>(state)) return "PartyPrep";
    if (state_is<Leaderboard>(state)) return "Leaderboard";
    if (auto minigame = dynamic_cast<MiniGame*>(state)) {
        switch (minigame->stage()) {
            case MiniGameStage::INTRODUCTION: return "INTRODUCTION";
            case MiniGameStage::PLAYING: return "PLAYING";
            case MiniGameStage::ENDING: return "ENDING";
            case MiniGameStage::RESULT: return "RESULT";
        }
    }
    return "?";
}

// The minigame that just ended placed each of `players` exactly once, within 1..its result size
// (Game::last_result). A result may also hold players removed mid-game.
inline void check_everyone_placed(TestParty& test, const std::vector<Client*>& players) {
    const std::vector<std::pair<int, int>>& result = test.game()->last_result();
    for (Client* player : players) {
        int times = 0;
        for (const auto& [client_id, placement] : result) {
            if (client_id != player->client_id) continue;
            times++;
            CHECK(placement >= 1);
            CHECK(placement <= (int)result.size());
        }
        CHECK_MESSAGE(times == 1, player->name << " is placed " << times << " times");
    }
}

inline std::string join_screens(const std::vector<std::string>& screens) {
    std::string result;
    for (const auto& s : screens) result += (result.empty() ? "" : " → ") + s;
    return result;
}

const std::vector<std::string> PLAYED = {"INTRODUCTION", "PLAYING", "RESULT", "Leaderboard", "PartyPrep"};
const std::vector<std::string> PLAYED_WITH_LINGER = {"INTRODUCTION", "PLAYING", "ENDING", "RESULT", "Leaderboard", "PartyPrep"};

#endif //PEOPLEPARTY_BACKEND_TEST_PARTY_H
