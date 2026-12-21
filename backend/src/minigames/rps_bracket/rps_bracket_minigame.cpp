//
// Created by itssiem on 6/7/24.
//

#include <cmath>
#include "rps_bracket_minigame.h"
#include "../../game.h"
#include "../../util/random.h"

RPSBracket_MiniGame::RPSBracket_MiniGame(Game *game) : MiniGame(game, 500 MILLISECONDS) {
    result_duration = 5 SECONDS;
}

void RPSBracket_MiniGame::on_start() {
    players = MiniGame::players();
    if (players.size() < 2) {
        // Nothing to play: an empty result screen
        end_game();
        return;
    }
    create_matches(players);
    send_players_update();
}

void RPSBracket_MiniGame::create_matches(std::vector<Client *> players) {
    // shuffle the players
    pp::shuffle(players.begin(), players.end());
    
    const int pn = players.size();
    const int rn = (int) ceil(log2(pn));
    const int mn = pow(2, rn) - 1;
    matches.resize(mn);

    for (int i = 0; i < mn; i++) {
        matches[i].player1 = nullptr;
        matches[i].player2 = nullptr;
        matches[i].player1_choice = RPS_Choice::NONE;
        matches[i].player2_choice = RPS_Choice::NONE;
        matches[i].winner = nullptr;
        matches[i].remaining_time = match_time;
    }

    if (mn == 1) {
        matches[0].player1 = players[0];
        matches[0].player2 = players[1];
        return;
    }

    int matches_in_outer_round = mn / 2 + 1;
    int start_index = matches_in_outer_round - 1;
    std::vector<int> population_order;
    for(int i = 0; i < matches_in_outer_round / 2; i++) {
        population_order.push_back(start_index + i);
        population_order.push_back(start_index + i + matches_in_outer_round / 2);
    }
    for(int i = 0; i < population_order.size(); i++) {
        int index = population_order[i];
        matches[index].player1 = players[i];
    }

    for(int i = 0; i < population_order.size(); i++) {
        int index = population_order[i];
        if (i + population_order.size() >= players.size()) {
            break;
        }
        matches[index].player2 = players[i + population_order.size()];
    }

    for(int i = 0; i < matches.size(); i++) {
        if (matches[i].player1 == nullptr || matches[i].player2 == nullptr) {
            evaluate_match(&matches[i]);
            matches[i].player1 = nullptr;
            matches[i].player2 = nullptr;
        }
    }

}

void RPSBracket_MiniGame::evaluate_match(RPS_Match* match) {

    // If one player is missing, the other player wins
    if (match->player1 == nullptr || match->player2 == nullptr) {
        if (match->player1 == nullptr) {
            match->winner = match->player2;
        } else {
            match->winner = match->player1;
        }
        promote_winners();
        return;
    }

    // A player removed from the party (reconnect grace expired) forfeits; if both are gone, the
    // coin flip below decides as for two idle players
    if (match->player1->removed != match->player2->removed) {
        Client* loser = match->player1->removed ? match->player1 : match->player2;
        match->winner = match->player1->removed ? match->player2 : match->player1;
        minigame_result.push(loser);
        promote_winners();
        return;
    }

    // If both players have not made a choice, randomly select a winner
    if (match->player1_choice == NONE && match->player2_choice == NONE) {
        if (pp::random_int(0, 1) == 0) {
            match->winner = match->player1;
            minigame_result.push(match->player2);
        } else {
            match->winner = match->player2;
            minigame_result.push(match->player1);
        }
        promote_winners();
        return;
    }

    // If one player has not made a choice, the other player wins
    if (match->player1_choice == NONE || match->player2_choice == NONE) {
        if (match->player1_choice == NONE) {
            match->winner = match->player2;
            minigame_result.push(match->player1);
        } else {
            match->winner = match->player1;
            minigame_result.push(match->player2);
        }
        promote_winners();
        return;
    }

    // If both players have made a choice, evaluate the match
    if (match->player1_choice == match->player2_choice) {
        match->remaining_time = match_time;
        match->player1_choice = NONE;
        match->player2_choice = NONE;
        return;
    } else if (match->player1_choice == ROCK && match->player2_choice == SCISSORS) {
        match->winner = match->player1;
        minigame_result.push(match->player2);
    } else if (match->player1_choice == PAPER && match->player2_choice == ROCK) {
        match->winner = match->player1;
        minigame_result.push(match->player2);
    } else if (match->player1_choice == SCISSORS && match->player2_choice == PAPER) {
        match->winner = match->player1;
        minigame_result.push(match->player2);
    } else {
        match->winner = match->player2;
        minigame_result.push(match->player1);
    }

    promote_winners();
}

void RPSBracket_MiniGame::promote_winners() {
    for (int i = 0; i < matches.size(); i++) {
        RPS_Match& match = matches[i];
        int ri = log2(i + 1);
        int rl = pow(2, ri) - 1;
        int li = i - rl;
        int p1i = li * 2 + (pow(2, (ri + 1)) - 1);
        int p2i = p1i + 1;

        // final match send match update
        if (match.winner != nullptr && !match.sended_result) {
            send_match_update(match);
            match.sended_result = true;
        }

        if (p1i >= matches.size() || p2i >= matches.size()) {
            continue;
        }
        match.player1 = matches[p1i].winner;
        match.player2 = matches[p2i].winner;

        // send match result to show who won or lost
        if (matches[p1i].winner != nullptr) {
            if (!matches[p1i].sended_result) {
                send_match_update(matches[p1i]);
                matches[p1i].sended_result = true;
            }
            matches[p1i].remaining_time = 0;
        }
        if (matches[p2i].winner != nullptr) {
            if (!matches[p2i].sended_result) {
                send_match_update(matches[p2i]);
                matches[p2i].sended_result = true;
            }
            matches[p2i].remaining_time = 0;
        }
    }
}

void RPSBracket_MiniGame::update_matches(int delta_time) {
    for (RPS_Match &match : matches) {
        if (match.winner != nullptr) {
            continue;
        }

        if (match.player1 == nullptr || match.player2 == nullptr) {
            continue;
        }

        // A removed player's match is decided at once, not after its 12 s
        if (match.remaining_time <= 0 || (match.player1_choice != RPS_Choice::NONE && match.player2_choice != RPS_Choice::NONE) ||
            match.player1->removed || match.player2->removed) {
            evaluate_match(&match);
        }

        match.remaining_time -= delta_time;
    }
}

void RPSBracket_MiniGame::on_tick(int delta_time) {
    if (matches[0].winner != nullptr) {
        minigame_result.push(matches[0].winner);
        // No return: the rest of this last tick still sends the host the final bracket
        end_game();
    }
    update_matches(delta_time);
    send_host_update();
    send_players_update();
}

void RPSBracket_MiniGame::send_host_update() {
    flatbuffers::FlatBufferBuilder builder;
    std::vector<flatbuffers::Offset<FB_RPSMatch>> matchesvec;
    for (RPS_Match &match : matches) {
        auto name1 =  builder.CreateString((match.player1 != nullptr) ? match.player1->name.c_str() : "");
        auto name2 =  builder.CreateString((match.player2 != nullptr) ? match.player2->name.c_str() : "");
        auto winner =  builder.CreateString((match.winner != nullptr) ? match.winner->name.c_str() : "");
        auto matchbuf = CreateFB_RPSMatch(builder, name1, name2, winner);
        matchesvec.push_back(matchbuf);
    }
    auto matchesbuf = builder.CreateVector(matchesvec);
    auto payload = CreateRPSBracketHostPayload(builder, matchesbuf);
    send([](Client* client) { return client->party->host == client; }, builder, payload);
}

void RPSBracket_MiniGame::send_results() {
    // No result payload: the final bracket, sent by the last on_tick, stays on screen. Never call
    // getMinigameResult() here, it pops the bracket stack (and this runs again on every resume).
}

std::vector<std::pair<Client *, int>> RPSBracket_MiniGame::getMinigameResult() {
    std::vector<Client *> res;
    while (!minigame_result.empty()) {
        res.push_back(minigame_result.top());
        minigame_result.pop();
    }

    // give placement to players (players can have the same placement for example there are 2 on placement 3)
    int current_placement = 1;
    int players_same_left = 1; // counter
    std::vector<std::pair<Client *, int>> result;

    for (int i = 0; i < res.size(); i++) {
        if (players_same_left == 1) {
            result.push_back(std::make_pair(res[i], current_placement));

            if (current_placement == 1) {
                current_placement++;
            } else {
                current_placement = current_placement * 2 - 1;
            }
            players_same_left = current_placement - 1;
        } else {
            result.push_back(std::make_pair(res[i], current_placement));
            players_same_left--;
        }
    }

    return result;
}

void RPSBracket_MiniGame::process_input(const MiniGamePayloadType *payload, Client *from) {
    switch (payload->gamestatetype()) {
        case GameStateType_RPSBracketPlayerInput: {
            auto input = payload->gamestatepayload_as_RPSBracketPlayerInputPayload();
            for (RPS_Match &match : matches) {
                if (match.winner == nullptr) {
                    if (match.player1 == from) {
                        match.player1_choice = (RPS_Choice) input->choice();
                        send_match_update(match);
                    } else if (match.player2 == from) {
                        match.player2_choice = (RPS_Choice) input->choice();
                        send_match_update(match);
                    }
                }
            }
            break;
        }
    }
}

const Client* RPSBracket_MiniGame::current_opponent(const Client* player) const {
    for (const RPS_Match& match : matches) {
        if (match.winner != nullptr || match.player1 == nullptr || match.player2 == nullptr) continue;
        if (match.player1 == player) return match.player2;
        if (match.player2 == player) return match.player1;
    }
    return nullptr;
}

void RPSBracket_MiniGame::send_players_update() {
    for (auto match : matches) {
        // also only send when match remaining time is under 10, gives time to show the previous match result
        if (match.remaining_time > 0 
            && match.remaining_time < 10 SECONDS 
            && (match.player1 != nullptr || match.player2 != nullptr) 
            && match.winner == nullptr) {
            send_match_update(match);
        }
    }
}

void RPSBracket_MiniGame::send_match_update(const RPS_Match match) {
    if (match.player1 != nullptr) {
        flatbuffers::FlatBufferBuilder builder;
        auto winner = builder.CreateString(match.winner != nullptr ? match.winner->name : "");
        auto opponent_name = match.player2 != nullptr ? match.player2->name : "";
        auto payload = CreateRPSBracketPlayerPayload(builder, (FB_RPSChoice) match.player1_choice, (FB_RPSChoice) match.player2_choice, builder.CreateString(opponent_name), winner, match.remaining_time);
        send([match](Client* c){ return c->client_id == match.player1->client_id;}, builder, payload);
    }
    if (match.player2 != nullptr) {
        flatbuffers::FlatBufferBuilder builder;
        auto winner = builder.CreateString(match.winner != nullptr ? match.winner->name : "");
        auto opponent_name = match.player1 != nullptr ? match.player1->name : "";
        auto payload = CreateRPSBracketPlayerPayload(builder, (FB_RPSChoice) match.player2_choice, (FB_RPSChoice) match.player1_choice, builder.CreateString(opponent_name), winner, match.remaining_time);
        send([match](Client* c){ return c->client_id == match.player2->client_id;}, builder, payload);
    }
}

