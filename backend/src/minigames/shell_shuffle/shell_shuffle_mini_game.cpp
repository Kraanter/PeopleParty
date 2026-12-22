// Created by PeopleParty on 2026-03-27.

#include "shell_shuffle_mini_game.h"
#include "../../game.h"
#include "../../util/random.h"
#include <cmath>
#include <climits>

ShellShuffle_MiniGame::ShellShuffle_MiniGame(Game* game) : RoundMiniGame(game, 50 MILLISECONDS)
{
    result_duration = 6 SECONDS;

    // Rounds until at most one player is left. The sub-phases use the countdown; the guess phase
    // ends the round itself, or earlier once every active player guessed.
    elimination = true;
    end_round_on_timeout = false;
    end_round_when_all_submitted = true;
    round_result_duration = 4 SECONDS;

    current_phase = ShellShuffle_Phase::REVEAL;
    remaining_time = 0;
    ball_cup_id = 0;
    swaps_remaining = 0;
    swap_cup_a = -1;
    swap_cup_b = -1;
    swap_duration = 650;
    current_swap_speed = 0.0f;
    swap_total_distance = 0.0f;
    reveal_time = 4 SECONDS;
    guess_time = 8 SECONDS;
    total_swaps = 5;
    num_cups = 3;
}

// ─── Rounds ──────────────────────────────────────────────────────────────────

void ShellShuffle_MiniGame::on_round_start(int round)
{
    // set_difficulty is stateful (swap_duration), so it runs once per round, in order
    set_difficulty(round);
    reset_cups();
    for (auto& [id, player] : players)
    {
        player.guessed_cup = -1;
        player.was_correct = false;
    }
    start_reveal_phase();
}

void ShellShuffle_MiniGame::on_round_tick(int dt)
{
    switch (current_phase)
    {
        case ShellShuffle_Phase::REVEAL:
            update_reveal_phase(dt);
            break;
        case ShellShuffle_Phase::SHUFFLE:
            update_shuffle_phase(dt);
            break;
        case ShellShuffle_Phase::GUESS:
            remaining_time -= dt;
            if (remaining_time <= 0)
            {
                end_round();
                return;
            }
            break;
        case ShellShuffle_Phase::ROUND_RESULT:
            // Only set while the round result shows, which gets no round ticks
            return;
    }

    send_host_update();
    send_all_player_updates();
}

void ShellShuffle_MiniGame::on_round_end(int round)
{
    current_phase = ShellShuffle_Phase::ROUND_RESULT;
    remaining_time = round_result_duration;

    // A wrong guess, or none, eliminates
    int ball_pos = get_ball_position_index();
    for (auto& [id, player] : players)
    {
        if (player.eliminated) continue;
        player.was_correct = (player.guessed_cup == ball_pos);
        if (!player.was_correct) eliminate(player);
    }
}

void ShellShuffle_MiniGame::send_round_result()
{
    send_host_update();
    send_round_result_to_host();
    send_all_player_updates();
}

void ShellShuffle_MiniGame::update_reveal_phase(int dt)
{
    remaining_time -= dt;
    if (remaining_time <= 0)
    {
        start_shuffle_phase();
    }
}

void ShellShuffle_MiniGame::update_shuffle_phase(int dt)
{
    update_cup_positions(dt);

    if (swap_cup_a == -1)
    {
        if (swaps_remaining > 0)
        {
            start_next_swap();
        }
        else
        {
            start_guess_phase();
        }
    }
}

// ─── Phase transitions ───────────────────────────────────────────────────────

void ShellShuffle_MiniGame::start_reveal_phase()
{
    current_phase = ShellShuffle_Phase::REVEAL;
    remaining_time = reveal_time;
    countdown.start(reveal_time);
    send_all_player_updates();
}

void ShellShuffle_MiniGame::start_shuffle_phase()
{
    current_phase = ShellShuffle_Phase::SHUFFLE;
    remaining_time = -1;
    countdown.stop();
    swaps_remaining = total_swaps;
    swap_cup_a = -1;
    swap_cup_b = -1;
    send_all_player_updates();
    start_next_swap();
}

void ShellShuffle_MiniGame::start_guess_phase()
{
    current_phase = ShellShuffle_Phase::GUESS;
    remaining_time = guess_time;
    countdown.start(guess_time);
    send_all_player_updates();
}

// ─── Cup animation ───────────────────────────────────────────────────────────

void ShellShuffle_MiniGame::update_cup_positions(int dt)
{
    if (swap_cup_a == -1) return;

    float delta = current_swap_speed * dt;

    for (int idx : {swap_cup_a, swap_cup_b})
    {
        float diff = cups[idx].target_x - cups[idx].x_pos;
        if (std::abs(diff) <= delta)
        {
            cups[idx].x_pos = cups[idx].target_x;
        }
        else
        {
            cups[idx].x_pos += (diff > 0 ? 1.0f : -1.0f) * delta;
        }
    }

    // Compute depth arc: sin(progress * π), peaks at midpoint of the swap
    if (swap_total_distance > 0.0f)
    {
        float remaining = std::abs(cups[swap_cup_a].target_x - cups[swap_cup_a].x_pos);
        float progress = 1.0f - (remaining / swap_total_distance);
        float arc = std::sin(progress * M_PI);
        cups[swap_cup_a].depth =  arc;   // closer cup: grows
        cups[swap_cup_b].depth = -arc;   // farther cup: shrinks
    }

    if (cups[swap_cup_a].is_at_target() && cups[swap_cup_b].is_at_target())
    {
        cups[swap_cup_a].depth = 0.0f;
        cups[swap_cup_b].depth = 0.0f;
        swaps_remaining--;
        swap_cup_a = -1;
        swap_cup_b = -1;
    }
}

void ShellShuffle_MiniGame::start_next_swap()
{
    if (cups.size() < 2) return;

    int a, b;

    // Avoid repeating the same pair as last swap if possible
    int attempts = 0;
    do
    {
        a = pp::random_int(0, (int)cups.size() - 1);
        b = pp::random_int(0, (int)cups.size() - 1);
        attempts++;
    } while (a == b && attempts < 10);

    if (a == b) return;

    swap_cup_a = a;
    swap_cup_b = b;

    // Set targets to each other's current positions
    float target_a = cups[b].x_pos;
    float target_b = cups[a].x_pos;
    cups[a].target_x = target_a;
    cups[b].target_x = target_b;

    // Record total swap distance, compute per-swap speed so duration is constant
    swap_total_distance = std::abs(target_a - cups[a].x_pos);
    current_swap_speed = (swap_duration > 0 && swap_total_distance > 0.0f)
        ? swap_total_distance / static_cast<float>(swap_duration)
        : 1.0f;
    cups[a].depth = 0.0f;
    cups[b].depth = 0.0f;
}

// ─── Helpers ─────────────────────────────────────────────────────────────────

int ShellShuffle_MiniGame::get_ball_position_index() const
{
    auto sorted = get_cups_sorted_by_x();
    for (int i = 0; i < (int)sorted.size(); i++)
    {
        if (sorted[i] == ball_cup_id) return i;
    }
    return 0;
}

std::vector<int> ShellShuffle_MiniGame::get_cups_sorted_by_x() const
{
    std::vector<int> indices((int)cups.size());
    for (int i = 0; i < (int)cups.size(); i++) indices[i] = i;
    std::sort(indices.begin(), indices.end(), [this](int a, int b)
    {
        return cups[a].x_pos < cups[b].x_pos;
    });
    return indices;
}

void ShellShuffle_MiniGame::set_difficulty(int round)
{
    // Number of cups: starts at 3, +1 every 3 rounds, max 6
    num_cups = std::min(3 + (round - 1) / 3, 6);

    // Swap duration (ms): each swap takes this long regardless of cup distance
    // on the rounds when a cup is added, swaps are a bit slower to help players adjust
    if (round % 3 == 1 && round != 1)
    {
        // add some swap time during the rounds a cup is added
        swap_duration = std::min(swap_duration + 50, 1000);
    } else if (round < 3) {
        // slower decrease in early game
        swap_duration = std::max(200, swap_duration - 75);
    } else if (round < 8) {
        // decrease swap time
        swap_duration = std::max(200, swap_duration - 100);
    } else {
        // even less decrease when high in rounds
        swap_duration = std::max(200, swap_duration - 50);
    }

    // Number of swaps: 5 base + 1 per round, capped at 22
    total_swaps = std::min(4 + round, 22);

    // Reveal time: 4s early, 3s later
    reveal_time = (round <= 4) ? 4 SECONDS : 3 SECONDS;

    // Guess time: starts at 8s, decreases by 200ms per round, min 4s
    guess_time = std::max(4000, 8000 - (round - 1) * 200);
}

void ShellShuffle_MiniGame::reset_cups()
{
    cups.clear();

    float usable_width = MAP_WIDTH - 2.0f * CUP_MARGIN;
    float spacing = (num_cups > 1) ? usable_width / (float)(num_cups - 1) : 0.0f;

    for (int i = 0; i < num_cups; i++)
    {
        ShellShuffle_Cup cup;
        cup.x_pos = (num_cups == 1) ? MAP_WIDTH / 2.0f : CUP_MARGIN + i * spacing;
        cup.target_x = cup.x_pos;
        cups.push_back(cup);
    }

    // Randomly assign which cup starts with the ball
    ball_cup_id = pp::random_int(0, num_cups - 1);
}

// ─── Input handling ──────────────────────────────────────────────────────────

void ShellShuffle_MiniGame::process_round_input(const MiniGamePayloadType* payload, Client* from)
{
    if (payload->gamestatetype() != GameStateType_ShellShufflePlayerInput) return;

    if (current_phase != ShellShuffle_Phase::GUESS) return;

    ShellShuffle_Player* player = find_player(from);
    if (player == nullptr || player->eliminated) return;
    if (player->submitted) return;  // already guessed

    auto input = payload->gamestatepayload_as_ShellShufflePlayerInputPayload();
    if (input == nullptr) return;

    int chosen = (int)input->cup_index();
    if (chosen < 0 || chosen >= (int)cups.size()) return;

    player->guessed_cup = chosen;
    submit(*player);
    send_player_update(*player);
}

// ─── FlatBuffer sending ──────────────────────────────────────────────────────

void ShellShuffle_MiniGame::send_host_update()
{
    flatbuffers::FlatBufferBuilder builder;

    // Build cups vector (must be created before the table that references it)
    std::vector<flatbuffers::Offset<FBShellShuffleCup>> cup_offsets;
    cup_offsets.reserve(cups.size());
    for (const auto& cup : cups)
    {
        cup_offsets.push_back(CreateFBShellShuffleCup(builder, cup.x_pos, cup.depth));
    }
    auto cups_vec = builder.CreateVector(cup_offsets);

    // Ball is only visible in REVEAL and ROUND_RESULT
    short ball_index = -1;
    if (current_phase == ShellShuffle_Phase::REVEAL || current_phase == ShellShuffle_Phase::ROUND_RESULT)
    {
        ball_index = (short)ball_cup_id;
    }

    auto payload = CreateShellShuffleHostPayload(builder,
        (ShellShufflePhase)(int8_t)current_phase,
        (uint16_t)current_round,
        remaining_time,
        cups_vec,
        ball_index,
        (uint16_t)active_player_count(),
        MAP_WIDTH
    );

    send([this](Client* c) { return c == host(); }, builder, payload);
}

void ShellShuffle_MiniGame::send_player_update(const ShellShuffle_Player& player)
{
    flatbuffers::FlatBufferBuilder builder;

    auto payload = CreateShellShufflePlayerPayload(builder,
        (int8_t)current_phase,
        (uint16_t)current_round,
        remaining_time,
        (uint16_t)num_cups,
        player.eliminated,
        player.guessed_cup != -1,
        player.was_correct
    );

    Client* target = player.client;
    send([target](Client* c) { return c == target; }, builder, payload);
}

void ShellShuffle_MiniGame::send_all_player_updates()
{
    for (const auto& [id, player] : players)
    {
        send_player_update(player);
    }
}

void ShellShuffle_MiniGame::send_round_result_to_host()
{
    flatbuffers::FlatBufferBuilder builder;

    // Build player results vector
    std::vector<flatbuffers::Offset<FBShellShuffleRoundPlayerResult>> result_offsets;
    result_offsets.reserve(players.size());
    for (const auto& [id, player] : players)
    {
        // Only the players still in at this round's start: an earlier elimination isn't this round's
        if (player.eliminated && player.eliminated_in_round < current_round) continue;
        auto name = builder.CreateString(player.client->name);
        result_offsets.push_back(CreateFBShellShuffleRoundPlayerResult(builder,
            name,
            player.was_correct,
            (int16_t)player.guessed_cup
        ));
    }
    auto results_vec = builder.CreateVector(result_offsets);

    auto payload = CreateShellShuffleRoundResultPayload(builder,
        (uint16_t)current_round,
        (uint16_t)get_ball_position_index(),
        results_vec,
        (uint16_t)active_player_count()
    );

    send([this](Client* c) { return c == host(); }, builder, payload);
}

// ─── Result ──────────────────────────────────────────────────────────────────

void ShellShuffle_MiniGame::send_results()
{
    auto result = getMinigameResult();

    flatbuffers::FlatBufferBuilder builder;

    std::vector<flatbuffers::Offset<FBShellShuffleResultPair>> pair_offsets;
    pair_offsets.reserve(result.size());

    for (const auto& [client, placement] : result)
    {
        const ShellShuffle_Player* player = find_player(client);
        if (player == nullptr) continue;
        // The round a player was eliminated in; the survivors played every round
        int rounds_survived = player->eliminated ? player->eliminated_in_round : current_round;

        auto name = builder.CreateString(client->name);
        pair_offsets.push_back(CreateFBShellShuffleResultPair(builder,
            name,
            (uint16_t)placement,
            (uint16_t)rounds_survived
        ));
    }
    auto pairs_vec = builder.CreateVector(pair_offsets);

    auto payload = CreateShellShuffleResultPayload(builder, pairs_vec);

    send([](Client*) { return true; }, builder, payload);
}

// ─── Results / metadata ──────────────────────────────────────────────────────

// Those who lasted longer rank higher: survivors first, then the later elimination
bool ShellShuffle_MiniGame::ranks_before(const ShellShuffle_Player& a, const ShellShuffle_Player& b) const
{
    int ra = a.eliminated ? a.eliminated_in_round : INT_MAX;
    int rb = b.eliminated ? b.eliminated_in_round : INT_MAX;
    return ra > rb;
}

std::string ShellShuffle_MiniGame::get_display_name() { return "Shell Shuffle"; }
std::string ShellShuffle_MiniGame::get_camel_case_name() { return "shellShuffle"; }
std::string ShellShuffle_MiniGame::get_description() { return "Watch which cup hides the ball, then track it through the shuffle!"; }
