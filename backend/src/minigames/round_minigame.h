#ifndef PEOPLEPARTY_BACKEND_ROUND_MINIGAME_H
#define PEOPLEPARTY_BACKEND_ROUND_MINIGAME_H

#include <cstdint>
#include <map>
#include <type_traits>
#include <utility>
#include <vector>

#include "minigame.h"
#include "../util/client_order.h"
#include "../util/ranking.h"

// What every round game knows about a player. A game's player data derives from it:
//   struct MyPlayer : RoundPlayer { using RoundPlayer::RoundPlayer; int score = 0; };
// There is no default constructor, so `players[...]` can't insert a player by accident.
struct RoundPlayer {
    explicit RoundPlayer(Client* client) : client(client) {}

    Client* client;
    bool submitted = false;        // this round; reset for active players at every round start
    bool eliminated = false;
    int eliminated_in_round = 0;   // 0 = never
};

enum class RoundStage : std::uint8_t { PLAYING, ROUND_RESULT };

// The round loop six games share, on top of MiniGame's PLAYING stage
// (docs/archive/backend-infrastructure-plan.md, Recommendation D; docs/archive/phase-3-plan.md):
//   round start   ++current_round, reset `submitted`, countdown stopped, on_round_start(round).
//                 on_round_tick doesn't run on the tick a round starts.
//   PLAYING       on_round_tick(dt) every tick; then the round ends when every active player
//                 submitted (end_round_when_all_submitted) or the countdown expired
//                 (end_round_on_timeout). A game with sub-phases calls end_round() itself.
//   ROUND_RESULT  on_round_end(round) scores, then the countdown runs round_result_duration and
//                 send_round_result() shows it (again on a resume). Input is dropped. When it
//                 expires: end_game() after the last round, otherwise the next round starts.
// The game is over after max_rounds rounds, or, with `elimination`, once at most 1 player is
// still active. Players are the non-host clients at PLAYING start; a removed player is erased.
template <typename Player>
class RoundMiniGame : public MiniGame {
    static_assert(std::is_base_of_v<RoundPlayer, Player>, "a round game's Player derives from RoundPlayer");

public:
    using MiniGame::MiniGame;

    int round_number() const final { return current_round; }
    int max_round_count() const final { return max_rounds; }
    const char* round_stage_name() const final
    {
        // Only meaningful while the rounds run (not during the intro or the final result)
        if (stage() != MiniGameStage::PLAYING) return nullptr;
        return round_stage == RoundStage::PLAYING ? "PLAYING" : "ROUND_RESULT";
    }

    // Ranked best-first by ranks_before, in client_id order within a tie. Override only to
    // order players differently within a tie (MemoryMixer).
    std::vector<std::pair<Client*, int>> getMinigameResult() override
    {
        return rank_by(player_list(), [](const Player* player) { return player->client; },
                       [this](const Player* a, const Player* b) { return ranks_before(*a, *b); });
    }

    // A removed player leaves the game (it no longer counts as active or for all-submitted). A
    // game that overrides this calls the base first.
    void clients_changed(int client_id, bool joined) override
    {
        if (!joined) players.erase(client_id);
    }

    // The base resends the intro or the results; the round result is resent here. A game that
    // overrides this calls the base first.
    void client_resumed(Client* client) override
    {
        MiniGame::client_resumed(client);
        if (stage() == MiniGameStage::PLAYING && round_stage == RoundStage::ROUND_RESULT) send_round_result();
    }

protected:
    // Per-game config, set in the constructor
    int max_rounds = 0;                       // 0 = no fixed count (elimination decides)
    int round_result_duration = 5 SECONDS;
    bool elimination = false;                 // the game also ends when active players <= 1
    bool end_round_when_all_submitted = true;
    bool end_round_on_timeout = true;         // false when sub-phases use `countdown` too

    std::map<int, Player> players;            // client_id → player
    int current_round = 0;
    RoundStage round_stage = RoundStage::PLAYING;

    // A round starts: reset per-round data, draw this round's randomness, start the countdown
    // (stopped on entry). May send.
    virtual void on_round_start(int round) = 0;
    // One tick of the round (PLAYING only): sub-phases and sends. May call end_round().
    virtual void on_round_tick(int dt) {}
    // A MiniGame message during a round (never during its result). Look players up with
    // find_player(); mark a final answer with submit().
    virtual void process_round_input(const MiniGamePayloadType* payload, Client* from) = 0;
    // The round is over: score it, eliminate(), and keep what the round result shows
    virtual void on_round_end(int round) = 0;
    // The round result screen: sent when ROUND_RESULT starts and again on a resume
    virtual void send_round_result() = 0;
    // The final ranking: true when `a` places strictly before `b` (a strict weak ordering)
    virtual bool ranks_before(const Player& a, const Player& b) const = 0;

    // PLAYING → ROUND_RESULT. Only acts during a round of a playing game, so repeated calls are
    // harmless. Return from the calling hook after it.
    void end_round()
    {
        if (stage() != MiniGameStage::PLAYING || round_stage != RoundStage::PLAYING) return;
        on_round_end(current_round);
        round_stage = RoundStage::ROUND_RESULT;
        // Started before the send, so the round result frame carries its timer
        countdown.start(round_result_duration);
        send_round_result();
    }

    // Never inserts: nullptr for the host, a late joiner or a removed player
    Player* find_player(const Client* client)
    {
        if (client == nullptr) return nullptr;
        auto it = players.find(client_id_of(client));
        return it == players.end() ? nullptr : &it->second;
    }
    const Player* find_player(const Client* client) const
    {
        if (client == nullptr) return nullptr;
        auto it = players.find(client_id_of(client));
        return it == players.end() ? nullptr : &it->second;
    }

    // The usual audience of a round game's frames: the host and every player still in the game (not
    // a late joiner). A send<T> filter.
    bool is_host_or_player(const Client* client) const { return client == host() || find_player(client) != nullptr; }

    void submit(Player& player) { player.submitted = true; }

    void eliminate(Player& player)
    {
        if (player.eliminated) return;
        player.eliminated = true;
        player.eliminated_in_round = current_round;
    }

    int active_player_count() const
    {
        int count = 0;
        for (const auto& [id, player] : players) {
            if (!player.eliminated) count++;
        }
        return count;
    }

    bool all_active_submitted() const
    {
        for (const auto& [id, player] : players) {
            if (!player.eliminated && !player.submitted) return false;
        }
        return true;
    }

    bool is_last_round() const
    {
        return (max_rounds > 0 && current_round >= max_rounds) || (elimination && active_player_count() <= 1);
    }

    // Every player, in client_id order
    std::vector<const Player*> player_list() const
    {
        std::vector<const Player*> list;
        list.reserve(players.size());
        for (const auto& [id, player] : players) list.push_back(&player);
        return list;
    }

    void on_start() final
    {
        // MiniGame::players(): the member `players` hides it
        for (Client* client : MiniGame::players()) players.emplace(client_id_of(client), Player(client));
        start_round();
    }

    void on_tick(int dt) final
    {
        if (round_stage == RoundStage::PLAYING) {
            on_round_tick(dt);
            // The game ended the round (or the game) itself
            if (round_stage != RoundStage::PLAYING || stage() != MiniGameStage::PLAYING) return;
            if ((end_round_when_all_submitted && all_active_submitted()) ||
                (end_round_on_timeout && countdown.expired())) {
                end_round();
            }
            return;
        }

        // ROUND_RESULT; checked at expiry, so a player removed during the result counts
        if (!countdown.expired()) return;
        if (is_last_round()) {
            end_game();
        } else {
            start_round();
        }
    }

    void process_input(const MiniGamePayloadType* payload, Client* from) final
    {
        if (round_stage != RoundStage::PLAYING) return;
        process_round_input(payload, from);
    }

private:
    void start_round()
    {
        ++current_round;
        round_stage = RoundStage::PLAYING;
        for (auto& [id, player] : players) {
            if (!player.eliminated) player.submitted = false;
        }
        // A round without a timer of its own must not end on the round result's expired one
        countdown.stop();
        on_round_start(current_round);
    }
};

#endif //PEOPLEPARTY_BACKEND_ROUND_MINIGAME_H
