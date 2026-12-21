//
// Created by itssiem on 5/15/24.
//

#include "game_state.h"
#include "game.h"
#include "util/flatbuffer/flatbuffer_message_builder.h"

namespace {
int live_states = 0;  // single-threaded: everything runs on the loop thread
}

GameState::GameState(Game* game, int tick_interval) : tick_interval(tick_interval) {
    this->game = game;
    live_states++;
}

GameState::~GameState() {
    live_states--;
}

int GameState::live_count() {
    return live_states;
}

void GameState::set_paused(bool pause) {
    if (pause != paused) {
        paused = pause;
        on_pause_changed(pause);
        // Not ticked while paused: the loop can idle, and the countdown holds
        game->refresh_ticker();
    }

    // Always broadcast, so every screen agrees even when the value didn't change
    game->party->send_message([](Client* client) { return true; }, FlatbufferMessageBuilder::buildPauseMessage(pause));
}

void GameState::finished() {
    game->state_finished(this);
}
