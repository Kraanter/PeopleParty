//
// Created by itssiem on 5/14/24.
//

#include "minigame.h"
#include "../game.h"

namespace {
// The intro screen is resent this often, whatever the game's tick
constexpr int INTRODUCTION_RESEND = 500 MILLISECONDS;
}

MiniGame::MiniGame(Game* game, int tick_interval) : GameState(game, tick_interval) {
}

void MiniGame::start() {
    stage_ = MiniGameStage::INTRODUCTION;
    intro_since_send = 0;
    countdown.start(introduction_duration);
    send_introduction([](Client*) { return true; });
}

void MiniGame::tick(int dt) {
    // Game ticked `countdown` right before this
    switch (stage_) {
        case MiniGameStage::INTRODUCTION:
            if (countdown.expired()) {
                stage_ = MiniGameStage::PLAYING;
                countdown.stop();
                on_start();
                return;
            }
            intro_since_send += dt;
            if (intro_since_send >= INTRODUCTION_RESEND) {
                intro_since_send -= INTRODUCTION_RESEND;
                send_introduction([](Client*) { return true; });
            }
            return;
        case MiniGameStage::PLAYING:
            on_tick(dt);
            return;
        case MiniGameStage::ENDING:
            // No on_tick: the game is over, its last frame stays on screen
            linger_left -= dt;
            if (linger_left <= 0) enter_result();
            return;
        case MiniGameStage::RESULT:
            if (countdown.expired()) finished();
            return;
    }
}

void MiniGame::process_input(const Message* payload, Client* from) {
    // Pause messages never get here (Game::process_input handles them). Input outside PLAYING
    // (intro, linger, result screen) has nothing to act on.
    if (stage_ != MiniGameStage::PLAYING || payload->type() != MessageType_MiniGame) return;

    auto minigame_payload = payload->payload_as_MiniGamePayloadType();
    if (minigame_payload == nullptr) return;
    process_input(minigame_payload, from);
}

void MiniGame::client_resumed(Client* client) {
    if (stage_ == MiniGameStage::INTRODUCTION) {
        send_introduction([client](Client* c) { return c == client; });
    } else if (stage_ == MiniGameStage::RESULT) {
        send_results();
    }
}

void MiniGame::end_game(int linger) {
    if (stage_ != MiniGameStage::PLAYING) return;

    if (linger > 0) {
        stage_ = MiniGameStage::ENDING;
        countdown.stop();
        linger_left = linger;
        return;
    }
    enter_result();
}

void MiniGame::enter_result() {
    stage_ = MiniGameStage::RESULT;
    countdown.start(result_duration);
    send_results();
}

Client* MiniGame::host() const {
    return game->party->host;
}

std::vector<Client*> MiniGame::players() const {
    std::vector<Client*> result;
    for (Client* client : game->get_clients()) {
        if (!client->isHost) result.push_back(client);
    }
    return result;
}

void MiniGame::send_payload(const std::function<bool(Client*)>& filter, flatbuffers::FlatBufferBuilder& builder,
                            GameStateType type, GameStatePayload tag, flatbuffers::Offset<void> payload) {
    auto name = builder.CreateString(get_camel_case_name());
    auto wrapper = CreateMiniGamePayloadType(builder, name, type, tag, payload);
    game->party->send_gamestate(filter, builder, wrapper.Union());
}

void MiniGame::send_introduction(const std::function<bool(Client*)>& filter) {
    flatbuffers::FlatBufferBuilder builder;
    auto name = builder.CreateString(get_display_name());
    auto description = builder.CreateString(get_description());
    auto payload = CreateMiniGameIntroductionPayload(builder, name, description, countdown.remaining());
    send(filter, builder, payload);
}
