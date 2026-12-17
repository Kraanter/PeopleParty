//
// Created by itssiem on 5/14/24.
//

#ifndef PEOPLEPARTY_BACKEND_MINIGAME_H
#define PEOPLEPARTY_BACKEND_MINIGAME_H

#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "../game_state.h"
#include "../util/defines.h"

class Game;

// The MiniGamePayloadType wrapper around a minigame payload: the union tag and GameStateType come
// from T, so they can't mismatch. builder.sh emits both enums from one list; the union only adds
// NONE = 0 in front (guarded by tests/union-tag-test.cpp). `round`/`max_rounds` are the sending
// game's round_number()/max_round_count() (0 = none). Used by MiniGame::send and the dev scenarios'
// bot input.
template <typename T>
flatbuffers::Offset<MiniGamePayloadType> wrap_minigame_payload(flatbuffers::FlatBufferBuilder& builder, const std::string& minigame,
                                                               flatbuffers::Offset<T> payload, int round = 0, int max_rounds = 0)
{
    constexpr GameStatePayload tag = GameStatePayloadTraits<T>::enum_value;
    static_assert(tag != GameStatePayload_NONE, "T is not a GameStatePayload member");
    auto name = builder.CreateString(minigame);
    return CreateMiniGamePayloadType(builder, name, static_cast<GameStateType>(tag - 1), tag, payload.Union(),
                                     static_cast<int16_t>(round), static_cast<int16_t>(max_rounds));
}

enum class MiniGameStage : std::uint8_t { INTRODUCTION, PLAYING, ENDING, RESULT };

inline const char* stage_name(MiniGameStage stage)
{
    switch (stage) {
        case MiniGameStage::INTRODUCTION: return "INTRODUCTION";
        case MiniGameStage::PLAYING: return "PLAYING";
        case MiniGameStage::ENDING: return "ENDING";
        case MiniGameStage::RESULT: return "RESULT";
    }
    return "?";
}

// The lifecycle every minigame shares, driven by Game's fixed tick (no timers):
//   INTRODUCTION  the intro screen, sent at once and then every 500 ms of `countdown`
//   PLAYING       on_start() once, then on_tick(dt) every tick; input reaches the game only here
//   ENDING        end_game(linger) waits `linger` ms with no ticks and no input
//   RESULT        send_results() once, then finished() after result_duration
// A game declares its tick in its constructor (`: MiniGame(game, 33)`) and implements the hooks.
// See docs/backend-infrastructure-plan.md, Recommendation C.
class MiniGame : public GameState {
public:
    explicit MiniGame(Game* game, int tick_interval = DEFAULT_TICK_INTERVAL);

    void start() final;
    void tick(int dt) final;
    void process_input(const Message* payload, Client* from) final;
    // Resends the intro (INTRODUCTION) or the results (RESULT). A game that overrides this calls
    // the base first.
    void client_resumed(Client* client) override;

    // Placements, first is client, second is placement. Called once by Game when the result
    // screen ends (RPSBracket's pops its bracket).
    virtual std::vector<std::pair<Client*, int>> getMinigameResult() = 0;
    MiniGameStage stage() const { return stage_; }
    // The round being played, 1-based, from the tick its first sub-phase begins (where
    // RoundMiniGame's on_round_start runs); 0 for a game without rounds. Scenario inputs are timed
    // from it, and send<T> stamps it into every frame's wrapper (MiniGamePayloadType.round).
    virtual int round_number() const { return 0; }
    // The fixed round count (MiniGamePayloadType.max_rounds); 0 for no rounds, or when elimination
    // decides when the game ends
    virtual int max_round_count() const { return 0; }
    // The round loop's stage while PLAYING (RoundMiniGame: "PLAYING" or "ROUND_RESULT"); nullptr
    // otherwise and for a game without rounds. Read by the scenario frame recorder for its screen key.
    virtual const char* round_stage_name() const { return nullptr; }

    virtual std::string get_display_name() = 0;
    virtual std::string get_camel_case_name() = 0;
    virtual std::string get_description() = 0;

protected:
    // Per-game config, set in the constructor
    int introduction_duration = 7 SECONDS;
    int result_duration = 5 SECONDS;

    // PLAYING starts (was start_minigame). `countdown` is stopped; start it for a public timer.
    // May call end_game().
    virtual void on_start() = 0;
    // One tick while PLAYING (was update)
    virtual void on_tick(int dt) = 0;
    // The result screen, sent to everyone once when RESULT starts and again on a resume
    virtual void send_results() = 0;
    // A MiniGame message from a client, only while PLAYING. `from` may be a client the game
    // doesn't know (a late joiner): look it up, never insert it.
    virtual void process_input(const MiniGamePayloadType* payload, Client* from) = 0;

    // PLAYING → RESULT, or PLAYING → ENDING for `linger` ms first (the last frame stays on screen).
    // Only acts in PLAYING, so repeated calls are harmless. Return from the calling hook after it.
    void end_game(int linger = 0);

    // The party's host now (never cache it: the host can change between queueing and playing)
    Client* host() const;
    // The party's current non-host clients
    std::vector<Client*> players() const;

    // Sends a minigame payload: the union tag and GameStateType come from T, so they can't mismatch.
    // The wrapper also carries round_number()/max_round_count().
    template <typename T>
    void send(const std::function<bool(Client*)>& filter, flatbuffers::FlatBufferBuilder& builder, flatbuffers::Offset<T> payload)
    {
        send_wrapper(filter, builder,
                     wrap_minigame_payload(builder, get_camel_case_name(), payload, round_number(), max_round_count()));
    }

private:
    // Not a template: Game and Party are incomplete here
    void send_wrapper(const std::function<bool(Client*)>& filter, flatbuffers::FlatBufferBuilder& builder,
                      flatbuffers::Offset<MiniGamePayloadType> wrapper);
    void send_introduction(const std::function<bool(Client*)>& filter);
    void enter_result();

    MiniGameStage stage_ = MiniGameStage::INTRODUCTION;
    int intro_since_send = 0;  // ms of intro since the last intro send
    int linger_left = 0;       // ms of ENDING left
};

#endif //PEOPLEPARTY_BACKEND_MINIGAME_H
