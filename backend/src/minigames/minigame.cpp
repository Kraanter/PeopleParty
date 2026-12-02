//
// Created by itssiem on 5/14/24.
//

#include "minigame.h"
#include "../game.h"
#include "../util/flatbuffer/flatbuffer_message_builder.h"

MiniGame::MiniGame(Game *game) : GameState(game) {
}

void MiniGame::finished() {
    if (game->party->settings->number_of_rounds != 0 && game->party->settings->current_round >= game->party->settings->number_of_rounds) {
        game->party->settings->game_finished = true;
    }
    game->update_leaderboard(getMinigameResult());
    game->nextGameState<decltype(*this)>();
}

void MiniGame::start() {
    start_introduction();
}

void MiniGame::process_input(const Message *payload, Client *from) {
    switch(payload->type()) {
        case MessageType::MessageType_MiniGame: {
            auto miniGamePayload = payload->payload_as_MiniGamePayloadType();
            process_input(miniGamePayload, from);
            break;
        }
        case MessageType::MessageType_Pause: {
            auto pausePayload = payload->payload_as_PausePayloadType();
            if (pausePayload == nullptr) return;

            set_paused(pausePayload->pause());
        }
    }
}

void MiniGame::set_paused(bool pause) {
    if (pause != paused) {
        if (pause) {
            this->pause();
        } else {
            resume();
        }
        paused = pause;
    }

    //send to everyone
    game->party->send_message([](Client* client) { return true; }, FlatbufferMessageBuilder::buildPauseMessage(pause));
}

void MiniGame::send_minigame_introduction(const std::string &minigame_name_camel_case, int time_left, const std::string &minigame_name, const std::string &minigame_description) {
    flatbuffers::FlatBufferBuilder builder;

    auto name = builder.CreateString(minigame_name);
    auto description = builder.CreateString(minigame_description);

    auto payload = CreateMiniGameIntroductionPayload(builder, name, description, time_left);

    auto name_camel_case = builder.CreateString(minigame_name_camel_case);
    auto gameStatePayload = CreateMiniGamePayloadType(
        builder, 
        name_camel_case, 
        GameStateType_MiniGameIntroduction, 
        GameStatePayload_MiniGameIntroductionPayload, 
        payload.Union());

    game->party->send_gamestate([](Client* client) { return client == client; }, builder, gameStatePayload.Union());
}