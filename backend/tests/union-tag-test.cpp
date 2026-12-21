#include <doctest/doctest.h>

#include <string>

#include "../src/flatbuffer/messageClass_generated.h"

// MiniGame::send<T> derives the GameStateType from the union tag as `tag - 1`. That holds because
// schemes/builder.sh emits enum GameStateType and union GameStatePayload from one list, and the
// union only adds NONE = 0 in front. This pins it for every generated value.
TEST_CASE("GameStatePayload tag v is GameStateType v - 1, for every minigame payload") {
    CHECK_EQ(static_cast<int>(GameStatePayload_MAX) - 1, static_cast<int>(GameStateType_MAX));

    for (int v = 1; v <= static_cast<int>(GameStatePayload_MAX); v++) {
        auto tag = static_cast<GameStatePayload>(v);
        auto type = static_cast<GameStateType>(v - 1);
        CAPTURE(v);
        CHECK_EQ(std::string(EnumNameGameStateType(type)) + "Payload", std::string(EnumNameGameStatePayload(tag)));
    }
}
