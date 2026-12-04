#include <doctest/doctest.h>
#include <string>

#include "../src/util/flatbuffer/flatbuffer_message_builder.h"

// Links against the whole core and the generated header: a message built by the
// backend's own builder must verify and read back as the same message.
TEST_CASE("FlatbufferMessageBuilder round-trips a Pause message") {
    for (bool pause : {true, false}) {
        std::string bytes = FlatbufferMessageBuilder::buildPauseMessage(pause);
        auto data = reinterpret_cast<const uint8_t*>(bytes.data());

        flatbuffers::Verifier verifier(data, bytes.size());
        REQUIRE(VerifyMessageBuffer(verifier));

        const Message* message = GetMessage(data);
        CHECK_EQ(message->type(), MessageType_Pause);
        auto payload = message->payload_as_PausePayloadType();
        REQUIRE(payload != nullptr);
        CHECK_EQ(payload->pause(), pause);
    }
}

TEST_CASE("FlatbufferMessageBuilder round-trips a Host message") {
    std::string bytes = FlatbufferMessageBuilder::buildHostMessage(1234, "token");
    auto data = reinterpret_cast<const uint8_t*>(bytes.data());

    flatbuffers::Verifier verifier(data, bytes.size());
    REQUIRE(VerifyMessageBuffer(verifier));

    auto payload = GetMessage(data)->payload_as_HostPayloadType();
    REQUIRE(payload != nullptr);
    CHECK_EQ(payload->room_id(), 1234);
    REQUIRE(payload->session_token() != nullptr);
    CHECK_EQ(payload->session_token()->str(), "token");
}
