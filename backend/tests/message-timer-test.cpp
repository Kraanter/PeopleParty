#include <doctest/doctest.h>

#include <string>

#include "../src/party.h"

// Every message a state sends goes through finish_message, which stamps the state's public
// time-left into Message.timer (docs/archive/backend-infrastructure-plan.md, Phase 2a).

namespace {

// A leaderboard host-skip payload: any small payload will do
std::string finish(const Countdown* countdown) {
    flatbuffers::FlatBufferBuilder builder;
    auto skip = CreateLeaderboardHostSkipPayload(builder, true);
    auto payload = CreateLeaderboardPayloadType(builder, LeaderboardType_LeaderboardHostSkip,
                                                LeaderboardPayload_LeaderboardHostSkipPayload, skip.Union());
    return finish_message(builder, MessageType_Leaderboard, Payload_LeaderboardPayloadType, payload.Union(), countdown);
}

const Message* read(const std::string& bytes) {
    auto data = reinterpret_cast<const uint8_t*>(bytes.data());
    flatbuffers::Verifier verifier(data, bytes.size());
    REQUIRE(VerifyMessageBuffer(verifier));
    return GetMessage(data);
}

}  // namespace

TEST_CASE("finish_message stamps a public countdown into Message.timer") {
    Countdown countdown;
    countdown.start(10000);
    countdown.tick(2500);

    std::string bytes = finish(&countdown);
    const Message* message = read(bytes);
    CHECK_EQ(message->type(), MessageType_Leaderboard);
    REQUIRE(message->payload_as_LeaderboardPayloadType() != nullptr);
    REQUIRE(message->timer() != nullptr);
    CHECK_EQ(message->timer()->time_left(), 7500);
    CHECK_EQ(message->timer()->duration(), 10000);
}

TEST_CASE("finish_message leaves Message.timer out for a hidden, stopped or missing countdown") {
    Countdown hidden;
    hidden.start_hidden(4000);
    Countdown stopped;

    for (const Countdown* countdown : {(const Countdown*) &hidden, (const Countdown*) &stopped, (const Countdown*) nullptr}) {
        std::string bytes = finish(countdown);
        const Message* message = read(bytes);
        CHECK(message->timer() == nullptr);
        CHECK(message->payload_as_LeaderboardPayloadType() != nullptr);
    }
}
