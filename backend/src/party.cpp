#include "party.h"

#include "util/globals.h"
#include "util/game_loop.h"
#include "util/random.h"
#include "game.h"
#include "dev/scenario_director.h"

Party::Party(bool local_env) {
  party_id = generate_party_id();
  host = nullptr;
  game = nullptr;
  settings = new PartySettings(local_env);
}

Party::~Party() {
    if (game != nullptr) {
        delete game;
        game = nullptr;
    }
    if (settings != nullptr) {
        delete settings;
        settings = nullptr;
    }
}

void Party::start_game() {
    game = new Game(this);
    // After the assignment: the first state's sends read party->game for their timer
    game->start();
}

void Party::stop_game() {
    // A party is only ended from a socket handler or the sweep task, never from inside a timer
    // callback: that callback belongs to a state this deletes
    assert(!GameLoop::in_timer_callback());
    if (game != nullptr) {
        delete game;
        game = nullptr;
    }
}

const std::vector<Client *> Party::get_clients() {
    return client_repository.Find([&] (Client* client) {
        return client->party->party_id == this->party_id;
    });
}

Client* Party::get_client(int client_id) {
    std::vector<Client *> clients =  client_repository.Find([&] (Client* client) {
        return client->party->party_id == this->party_id && client->client_id == client_id;
    });

    if (clients.size() == 0) {
        return nullptr;
    } else {
        return clients.front();
    }
}

const void Party::send_message(const std::function<bool(Client *)> &expression, const std::string &message) {
    // Everything runs on the loop thread, so send directly (a detached client's send is a no-op)
    assert_loop_thread();
    // A scenario sees every frame (the lobby, the minigame, the leaderboard, pauses) for its
    // recording; heartbeats are empty and carry nothing to replay
    ScenarioDirector* director = game != nullptr && !message.empty() ? game->scenario() : nullptr;
    for (Client* client : get_clients()) {
        if (expression(client)) {
            if (director != nullptr) director->on_frame(client, message);
            client->send(message);
        }
    }
}

std::string finish_message(flatbuffers::FlatBufferBuilder &builder, MessageType type, Payload payload_type,
                           flatbuffers::Offset<> payload, const Countdown *countdown) {
    // Created before the Message table that references it; left out when there is no public timer
    flatbuffers::Offset<FBStateTimer> timer = 0;
    if (countdown != nullptr && countdown->public_time_left() >= 0) {
        timer = CreateFBStateTimer(builder, countdown->public_time_left(), countdown->public_duration());
    }

    builder.Finish(CreateMessage(builder, type, payload_type, payload, timer));
    return std::string(reinterpret_cast<const char *>(builder.GetBufferPointer()), builder.GetSize());
}

const Countdown *Party::current_countdown() {
    if (game == nullptr || game->current_state() == nullptr) return nullptr;
    return &game->current_state()->countdown;
}

const void Party::send_gamestate(const std::function<bool(Client *)> &expression, flatbuffers::FlatBufferBuilder &builder,
                           flatbuffers::Offset<> gamestate) {
    std::string message = finish_message(builder, MessageType_MiniGame, Payload_MiniGamePayloadType, gamestate, current_countdown());
    // A scenario fingerprints every minigame frame (not heartbeats or pause broadcasts, whose
    // timing is the wall clock's), to check a replay is identical
    if (ScenarioDirector* director = game != nullptr ? game->scenario() : nullptr) {
        for (Client* client : get_clients()) {
            if (expression(client)) director->on_sent(client, message);
        }
    }
    send_message(expression, message);
}

const void Party::send_party_prep(const std::function<bool(Client *)> &expression, flatbuffers::FlatBufferBuilder &builder,
                                  flatbuffers::Offset<> partyprep_payload) {
    send_message(expression, finish_message(builder, MessageType_PartyPrep, Payload_PartyPrepPayloadType, partyprep_payload, current_countdown()));
}

const void Party::send_leaderboard(const std::function<bool(Client *)> &expression, flatbuffers::FlatBufferBuilder &builder,
                            flatbuffers::Offset<> leaderboard_payload) {
    send_message(expression, finish_message(builder, MessageType_Leaderboard, Payload_LeaderboardPayloadType, leaderboard_payload, current_countdown()));
}

const void Party::clients_changed(int client_id, bool joined) {
    if (game != nullptr) {
        game->clients_changed(client_id, joined);
    }
}

std::ostream &operator<<(std::ostream &stream, Party &party) {
  std::string game_name = "Nothing";
  stream << party.party_id << ", playing " << game_name << ", "
         << party.get_clients().size() << " client_repository connected";
  return stream;
}

int generate_party_id() {
  int id = pp::random_int(1000, 9999);
  while (party_repository.contains(id)) {
    id++;
    if (id > 9999) {
      id = 1000;
    }
  }
  return id;
}
