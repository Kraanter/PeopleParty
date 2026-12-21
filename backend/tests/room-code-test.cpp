#include <doctest/doctest.h>

#include <string>

#include "../src/websocket.h"

// /join/:room/:name and /resume/:room/:token parse the room with parse_room_code. A number too big
// for an int used to reach std::stoi on /join, whose uncaught exception ended the server.
TEST_CASE("Room codes") {
    int party_id = -1;
    for (const std::string& room : {"", "12a4", "-1", "+1", " 1234", "1234567", "99999999999999999999"}) {
        CAPTURE(room);
        CHECK_FALSE(parse_room_code(room, party_id));
        CHECK_EQ(party_id, -1);
    }

    CHECK(parse_room_code("1234", party_id));
    CHECK_EQ(party_id, 1234);
    CHECK(parse_room_code("999999", party_id));
    CHECK_EQ(party_id, 999999);
}
