#include <doctest/doctest.h>

#include "test-party.h"

// The MiniGame stage machine (docs/archive/backend-infrastructure-plan.md, Recommendation C) on a
// test-only minigame, ticked directly the way Game::advance does: countdown first, then tick. The
// probe isn't the party's current state, so its finished() is ignored by Game; the full
// lobby → minigame → leaderboard flow is covered by game-flow-test and minigame-idle-test.

namespace {

class StageProbe : public MiniGame {
public:
    explicit StageProbe(Game* game) : MiniGame(game, 100) { result_duration = 3 SECONDS; }

    int starts = 0;
    int ticks = 0;
    int results_sent = 0;
    int inputs = 0;
    bool end_in_start = false;

    void step() {
        countdown.tick(tick_interval);
        tick(tick_interval);
    }
    void steps(int n) {
        for (int i = 0; i < n; i++) step();
    }
    void end(int linger = 0) { end_game(linger); }

    std::vector<std::pair<Client*, int>> getMinigameResult() override { return {}; }
    void clients_changed(int, bool) override {}
    std::string get_display_name() override { return "Stage Probe"; }
    std::string get_camel_case_name() override { return "stageProbe"; }
    std::string get_description() override { return "A test-only minigame"; }

protected:
    void on_start() override {
        starts++;
        if (end_in_start) end_game();
    }
    void on_tick(int) override { ticks++; }
    void send_results() override { results_sent++; }
    void process_input(const MiniGamePayloadType*, Client*) override { inputs++; }
};

// A MiniGame message, as a player's controller sends it
std::string minigame_input() {
    flatbuffers::FlatBufferBuilder builder;
    auto name = builder.CreateString("stageProbe");
    auto inner = CreateMiniGameIntroductionPayload(builder);
    auto payload = CreateMiniGamePayloadType(builder, name, GameStateType_MiniGameIntroduction,
                                             GameStatePayload_MiniGameIntroductionPayload, inner.Union());
    return finish_message(builder, MessageType_MiniGame, Payload_MiniGamePayloadType, payload.Union(), nullptr);
}

void deliver(GameState& state, const std::string& bytes, Client* from) {
    state.process_input(GetMessage(bytes.data()), from);
}

}  // namespace

TEST_CASE("MiniGame: intro → playing → ending → result, input only while playing") {
    TestParty test(2, "rps_bracket", 1);
    StageProbe probe(test.game());
    Client* player = test.players[0];
    const std::string input = minigame_input();

    probe.start();
    CHECK(probe.stage() == MiniGameStage::INTRODUCTION);
    CHECK_EQ(probe.countdown.public_time_left(), 7 SECONDS);
    CHECK_EQ(probe.countdown.public_duration(), 7 SECONDS);

    // Input during the intro is dropped
    deliver(probe, input, player);
    CHECK_EQ(probe.inputs, 0);

    // The intro lasts exactly introduction_duration of ticks; on_start runs once, with no on_tick
    // on that step, and the intro's countdown is stopped
    probe.steps(69);
    CHECK(probe.stage() == MiniGameStage::INTRODUCTION);
    CHECK_EQ(probe.countdown.remaining(), 100);
    CHECK_EQ(probe.starts, 0);
    probe.step();
    CHECK(probe.stage() == MiniGameStage::PLAYING);
    CHECK_EQ(probe.starts, 1);
    CHECK_EQ(probe.ticks, 0);
    CHECK_EQ(probe.countdown.public_time_left(), -1);

    probe.steps(5);
    CHECK_EQ(probe.ticks, 5);
    CHECK_EQ(probe.starts, 1);
    deliver(probe, input, player);
    CHECK_EQ(probe.inputs, 1);

    // A linger: no on_tick, no input, no results until it's over
    probe.end(1 SECONDS);
    CHECK(probe.stage() == MiniGameStage::ENDING);
    probe.steps(9);
    CHECK(probe.stage() == MiniGameStage::ENDING);
    CHECK_EQ(probe.ticks, 5);
    CHECK_EQ(probe.results_sent, 0);
    deliver(probe, input, player);
    CHECK_EQ(probe.inputs, 1);

    probe.step();
    CHECK(probe.stage() == MiniGameStage::RESULT);
    CHECK_EQ(probe.results_sent, 1);
    CHECK_EQ(probe.countdown.public_time_left(), 3 SECONDS);
    CHECK_EQ(probe.countdown.public_duration(), 3 SECONDS);

    // end_game only acts in PLAYING
    probe.end();
    probe.end(1 SECONDS);
    CHECK(probe.stage() == MiniGameStage::RESULT);
    CHECK_EQ(probe.results_sent, 1);
    deliver(probe, input, player);
    CHECK_EQ(probe.inputs, 1);

    // A resumed client gets the results again
    probe.client_resumed(player);
    CHECK_EQ(probe.results_sent, 2);

    probe.steps(29);
    CHECK_FALSE(probe.countdown.expired());
    probe.step();
    CHECK(probe.countdown.expired());
    CHECK(probe.stage() == MiniGameStage::RESULT);
    CHECK_EQ(probe.ticks, 5);
}

TEST_CASE("MiniGame: end_game without a linger goes straight to the result, also from on_start") {
    TestParty test(2, "rps_bracket", 1);

    SUBCASE("from on_tick's stage") {
        StageProbe probe(test.game());
        probe.start();
        probe.steps(70);
        REQUIRE(probe.stage() == MiniGameStage::PLAYING);
        probe.end();
        CHECK(probe.stage() == MiniGameStage::RESULT);
        CHECK_EQ(probe.results_sent, 1);
        CHECK_EQ(probe.countdown.remaining(), 3 SECONDS);
    }

    SUBCASE("from on_start (RPSBracket with too few players)") {
        StageProbe probe(test.game());
        probe.end_in_start = true;
        probe.start();
        probe.steps(70);
        CHECK(probe.stage() == MiniGameStage::RESULT);
        CHECK_EQ(probe.starts, 1);
        CHECK_EQ(probe.ticks, 0);
        CHECK_EQ(probe.results_sent, 1);
    }

    SUBCASE("ignored during the intro, and a resume there resends no results") {
        StageProbe probe(test.game());
        probe.start();
        probe.end();
        probe.client_resumed(test.players[0]);
        CHECK(probe.stage() == MiniGameStage::INTRODUCTION);
        CHECK_EQ(probe.results_sent, 0);
    }
}
