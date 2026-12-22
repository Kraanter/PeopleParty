#include <doctest/doctest.h>

#include <functional>
#include <vector>

#include "test-party.h"
#include "../src/minigames/round_minigame.h"
#include "../src/minigames/launch_party/launch_party_mini_game.h"
#include "../src/minigames/right_on_time/right_on_time_mini_game.h"
#include "../src/minigames/unscrambled/unscrambled_mini_game.h"

// The round loop (src/minigames/round_minigame.h, docs/archive/phase-3-plan.md) on a test-only round game,
// ticked directly the way Game::advance does: countdown first, then tick. The probe isn't the
// party's current state; it registers the party's players when PLAYING starts, like a real game.

namespace {

struct ProbePlayer : RoundPlayer {
    using RoundPlayer::RoundPlayer;
};

class RoundProbe : public RoundMiniGame<ProbePlayer> {
public:
    RoundProbe(Game* game, int rounds, bool eliminates) : RoundMiniGame(game, 100) {
        introduction_duration = 100;
        max_rounds = rounds;
        elimination = eliminates;
        round_result_duration = 1 SECONDS;
        result_duration = 1 SECONDS;
    }

    // Per-round countdown started by on_round_start; 0 = none
    int round_timer = 2 SECONDS;
    std::vector<int> started_rounds;
    int round_ticks = 0;
    int round_ends = 0;
    int round_results_sent = 0;
    int results_sent = 0;
    int inputs = 0;
    std::function<void(RoundProbe&)> on_tick_hook;
    std::function<void(RoundProbe&, int)> on_end_hook;

    void step() {
        countdown.tick(tick_interval);
        tick(tick_interval);
    }
    void steps(int n) {
        for (int i = 0; i < n; i++) step();
    }
    // Intro (one tick), then PLAYING with round 1 started
    void play() {
        start();
        step();
    }

    // Test access to the protected template API
    void set_end_when_all_submitted(bool on) { end_round_when_all_submitted = on; }
    void set_end_on_timeout(bool on) { end_round_on_timeout = on; }
    void finish_round() { end_round(); }
    void knock_out(Client* client) { eliminate(*find_player(client)); }
    bool plays(Client* client) { return find_player(client) != nullptr; }
    const ProbePlayer& player(Client* client) { return *find_player(client); }
    RoundStage round_stage_now() const { return round_stage; }
    int active() const { return active_player_count(); }

    std::string get_display_name() override { return "Round Probe"; }
    std::string get_camel_case_name() override { return "roundProbe"; }
    std::string get_description() override { return "A test-only round game"; }

protected:
    void on_round_start(int round) override {
        started_rounds.push_back(round);
        if (round_timer > 0) countdown.start(round_timer);
    }
    void on_round_tick(int) override {
        round_ticks++;
        if (on_tick_hook) on_tick_hook(*this);
    }
    void process_round_input(const MiniGamePayloadType*, Client* from) override {
        inputs++;
        if (ProbePlayer* player = find_player(from)) submit(*player);
    }
    void on_round_end(int round) override {
        round_ends++;
        if (on_end_hook) on_end_hook(*this, round);
    }
    void send_round_result() override { round_results_sent++; }
    void send_results() override { results_sent++; }
    // Survivors first, then whoever was knocked out later
    bool ranks_before(const ProbePlayer& a, const ProbePlayer& b) const override {
        if (a.eliminated != b.eliminated) return !a.eliminated;
        return a.eliminated_in_round > b.eliminated_in_round;
    }
};

// A MiniGame message, as a player's controller sends it
std::string minigame_input() {
    flatbuffers::FlatBufferBuilder builder;
    auto inner = CreateMiniGameIntroductionPayload(builder);
    auto payload = wrap_minigame_payload(builder, "roundProbe", inner);
    return finish_message(builder, MessageType_MiniGame, Payload_MiniGamePayloadType, payload.Union(), nullptr);
}

void deliver(GameState& state, const std::string& bytes, Client* from) {
    state.process_input(GetMessage(bytes.data()), from);
}

}  // namespace

TEST_CASE("RoundMiniGame: fixed rounds, each followed by its round result, then the results") {
    TestParty test(3, "rps_bracket", 1);
    RoundProbe probe(test.game(), 2, false);
    const std::string input = minigame_input();
    CHECK_EQ(probe.max_round_count(), 2);
    CHECK_EQ(probe.round_number(), 0);

    probe.play();
    REQUIRE(probe.stage() == MiniGameStage::PLAYING);
    // Round 1 starts on the PLAYING tick, with no on_round_tick on it
    CHECK_EQ(probe.started_rounds, std::vector<int>{1});
    CHECK_EQ(probe.round_number(), 1);
    CHECK_EQ(probe.round_ticks, 0);
    CHECK(probe.plays(test.players[0]));
    CHECK_FALSE(probe.plays(test.host));

    // The 2 s countdown ends the round on its 20th tick, after that tick's on_round_tick
    probe.steps(19);
    CHECK(probe.round_stage_now() == RoundStage::PLAYING);
    probe.step();
    CHECK_EQ(probe.round_ticks, 20);
    CHECK(probe.round_stage_now() == RoundStage::ROUND_RESULT);
    CHECK_EQ(probe.round_ends, 1);
    CHECK_EQ(probe.round_results_sent, 1);
    CHECK_EQ(probe.countdown.public_time_left(), 1 SECONDS);

    // No input and no on_round_tick during the round result
    deliver(probe, input, test.players[0]);
    CHECK_EQ(probe.inputs, 0);
    probe.steps(9);
    CHECK(probe.round_stage_now() == RoundStage::ROUND_RESULT);
    CHECK_EQ(probe.round_ticks, 20);

    // Round 2 starts on the tick the round result expires, again without an on_round_tick
    probe.step();
    CHECK_EQ(probe.started_rounds, std::vector<int>({1, 2}));
    CHECK_EQ(probe.round_number(), 2);
    CHECK(probe.round_stage_now() == RoundStage::PLAYING);
    CHECK_EQ(probe.round_ticks, 20);

    // The last round's result is shown too, then the minigame's results
    probe.steps(20);
    CHECK(probe.round_stage_now() == RoundStage::ROUND_RESULT);
    CHECK_EQ(probe.round_results_sent, 2);
    probe.steps(10);
    CHECK(probe.stage() == MiniGameStage::RESULT);
    CHECK_EQ(probe.results_sent, 1);
    CHECK_EQ(probe.started_rounds.size(), 2u);
}

TEST_CASE("RoundMiniGame: everyone submitted ends a round early, unless that's off") {
    TestParty test(3, "rps_bracket", 1);
    const std::string input = minigame_input();

    SUBCASE("on (the default)") {
        RoundProbe probe(test.game(), 2, false);
        probe.play();
        probe.steps(3);
        deliver(probe, input, test.players[0]);
        deliver(probe, input, test.players[1]);
        // The host's input reaches the game, but the host isn't a player
        deliver(probe, input, test.host);
        CHECK_EQ(probe.inputs, 3);
        probe.step();
        CHECK(probe.round_stage_now() == RoundStage::PLAYING);
        deliver(probe, input, test.players[2]);
        probe.step();
        CHECK(probe.round_stage_now() == RoundStage::ROUND_RESULT);
        CHECK_EQ(probe.round_ticks, 5);

        // `submitted` is reset when the next round starts
        probe.steps(10);
        REQUIRE_EQ(probe.round_number(), 2);
        CHECK_FALSE(probe.player(test.players[0]).submitted);
        probe.step();
        CHECK(probe.round_stage_now() == RoundStage::PLAYING);
    }

    SUBCASE("off") {
        RoundProbe probe(test.game(), 2, false);
        probe.set_end_when_all_submitted(false);
        probe.play();
        for (Client* player : test.players) deliver(probe, input, player);
        probe.steps(5);
        CHECK(probe.round_stage_now() == RoundStage::PLAYING);
        CHECK(probe.player(test.players[0]).submitted);
    }
}

TEST_CASE("RoundMiniGame: with end_round_on_timeout off, the game ends its rounds itself") {
    TestParty test(2, "rps_bracket", 1);
    RoundProbe probe(test.game(), 1, false);
    probe.set_end_on_timeout(false);
    probe.round_timer = 1 SECONDS;
    probe.play();

    probe.steps(15);
    CHECK(probe.countdown.expired());
    CHECK(probe.round_stage_now() == RoundStage::PLAYING);

    // end_round from on_round_tick: the base doesn't act on that tick any more
    probe.on_tick_hook = [](RoundProbe& p) { p.finish_round(); };
    probe.step();
    CHECK(probe.round_stage_now() == RoundStage::ROUND_RESULT);
    CHECK_EQ(probe.round_ends, 1);

    // Idempotent: a second end_round (or one during the round result) does nothing
    probe.finish_round();
    CHECK_EQ(probe.round_ends, 1);
    CHECK_EQ(probe.round_results_sent, 1);
}

TEST_CASE("RoundMiniGame: a round without a timer of its own isn't ended by the round result's") {
    TestParty test(2, "rps_bracket", 1);
    RoundProbe probe(test.game(), 2, false);
    probe.round_timer = 0;
    probe.play();
    probe.finish_round();
    probe.steps(10);
    REQUIRE_EQ(probe.round_number(), 2);
    CHECK_FALSE(probe.countdown.expired());
    probe.steps(50);
    CHECK(probe.round_stage_now() == RoundStage::PLAYING);
    CHECK_EQ(probe.countdown.public_time_left(), -1);
}

TEST_CASE("RoundMiniGame: elimination ends the game once at most one player is left") {
    TestParty test(3, "rps_bracket", 1);
    Client* first_out = test.players[0];
    Client* second_out = test.players[1];
    Client* winner = test.players[2];

    SUBCASE("one player out per round") {
        RoundProbe probe(test.game(), 0, true);
        CHECK_EQ(probe.max_round_count(), 0);
        probe.on_end_hook = [&](RoundProbe& p, int round) { p.knock_out(round == 1 ? first_out : second_out); };
        probe.play();

        probe.steps(20);
        CHECK_EQ(probe.active(), 2);
        CHECK_EQ(probe.player(first_out).eliminated_in_round, 1);
        probe.steps(10);
        REQUIRE_EQ(probe.round_number(), 2);
        CHECK(probe.stage() == MiniGameStage::PLAYING);

        // Only the active players need to submit: first_out is out
        deliver(probe, minigame_input(), second_out);
        deliver(probe, minigame_input(), winner);
        probe.step();
        CHECK(probe.round_stage_now() == RoundStage::ROUND_RESULT);
        CHECK_EQ(probe.active(), 1);
        probe.steps(10);
        CHECK(probe.stage() == MiniGameStage::RESULT);

        auto placements = probe.getMinigameResult();
        REQUIRE_EQ(placements.size(), 3u);
        CHECK_EQ(placements[0], std::make_pair(winner, 1));
        CHECK_EQ(placements[1], std::make_pair(second_out, 2));
        CHECK_EQ(placements[2], std::make_pair(first_out, 3));
    }

    SUBCASE("everyone out in the same round: they tie") {
        RoundProbe probe(test.game(), 0, true);
        probe.on_end_hook = [&](RoundProbe& p, int) {
            for (Client* player : test.players) p.knock_out(player);
        };
        probe.play();
        probe.steps(30);
        CHECK(probe.stage() == MiniGameStage::RESULT);
        for (const auto& [client, placement] : probe.getMinigameResult()) CHECK_EQ(placement, 1);
    }
}

TEST_CASE("RoundMiniGame: a removed player leaves the round") {
    TestParty test(3, "rps_bracket", 1);
    RoundProbe probe(test.game(), 2, false);
    const std::string input = minigame_input();
    probe.play();

    deliver(probe, input, test.players[0]);
    deliver(probe, input, test.players[1]);
    probe.step();
    CHECK(probe.round_stage_now() == RoundStage::PLAYING);

    // Game passes the removal on: the last one still to submit is gone, so the round is complete
    probe.clients_changed(test.players[2]->client_id, false);
    CHECK_FALSE(probe.plays(test.players[2]));
    CHECK_EQ(probe.active(), 2);
    probe.step();
    CHECK(probe.round_stage_now() == RoundStage::ROUND_RESULT);

    // A join mid-game changes nothing
    probe.clients_changed(test.players[2]->client_id, true);
    CHECK_FALSE(probe.plays(test.players[2]));
    CHECK_EQ(probe.getMinigameResult().size(), 2u);
}

TEST_CASE("RoundMiniGame: a resume during a round result gets the round result again") {
    TestParty test(2, "rps_bracket", 1);
    RoundProbe probe(test.game(), 2, false);
    probe.play();

    probe.client_resumed(test.players[0]);
    CHECK_EQ(probe.round_results_sent, 0);

    probe.finish_round();
    CHECK_EQ(probe.round_results_sent, 1);
    probe.client_resumed(test.players[0]);
    CHECK_EQ(probe.round_results_sent, 2);
}

TEST_CASE("RoundMiniGame: the wrapper carries the round") {
    flatbuffers::FlatBufferBuilder builder;
    auto inner = CreateMiniGameIntroductionPayload(builder);
    builder.Finish(wrap_minigame_payload(builder, "roundProbe", inner, 2, 3));
    auto wrapper = flatbuffers::GetRoot<MiniGamePayloadType>(builder.GetBufferPointer());
    CHECK_EQ(wrapper->round(), 2);
    CHECK_EQ(wrapper->max_rounds(), 3);

    flatbuffers::FlatBufferBuilder plain;
    auto plain_inner = CreateMiniGameIntroductionPayload(plain);
    plain.Finish(wrap_minigame_payload(plain, "roundProbe", plain_inner));
    auto plain_wrapper = flatbuffers::GetRoot<MiniGamePayloadType>(plain.GetBufferPointer());
    CHECK_EQ(plain_wrapper->round(), 0);
    CHECK_EQ(plain_wrapper->max_rounds(), 0);

    // What send<T> stamps: the converted round games report their round count
    TestParty test(2, "rps_bracket", 1);
    RightOnTime_Minigame right_on_time(test.game());
    LaunchParty_Minigame launch_party(test.game());
    Unscrambled_MiniGame unscrambled(test.game());
    CHECK_EQ(right_on_time.max_round_count(), 3);
    CHECK_EQ(launch_party.max_round_count(), 2);
    CHECK_EQ(unscrambled.max_round_count(), 4);
    CHECK_EQ(right_on_time.round_number(), 0);
}
