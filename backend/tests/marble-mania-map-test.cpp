#include <doctest/doctest.h>

#include <cmath>
#include <string>
#include <vector>

#include "../src/minigames/marble_mania/marble_mania_map.h"
#include "test-party.h"

// marble_mania's start: marbles nobody moves must not overlap, at spawn or once they're released.
// Overlap is only allowed while players place their marbles.

namespace {

// What MarbleMania_MiniGame builds (marble_mania_mini_game.cpp)
const Vector2D WORLD_MIN{-400.0f, -300.0f};
const Vector2D WORLD_MAX{400.0f, 5000.0f};

// Every marble's centre lies in the drop zone (clampToDropZone_'s band), and no two are closer than
// a marble's diameter (30), up to float noise
void check_spread(const MarbleManiaMap& map, size_t count, const std::string& when) {
    CAPTURE(when);
    std::vector<Vector2D> centres;
    for (const auto& [client, marble] : map.GetPlayerMarbles()) centres.push_back(marble->GetWorldPosition());
    REQUIRE_EQ(centres.size(), count);
    for (const Vector2D& c : centres) {
        CHECK(c.x >= WORLD_MIN.x + 15.0f - 0.01f);
        CHECK(c.x <= WORLD_MAX.x - 15.0f + 0.01f);
        CHECK(c.y >= WORLD_MIN.y + 20.0f - 0.01f);
        CHECK(c.y <= WORLD_MIN.y + 120.0f + 0.01f);
    }
    float closest = 1e9f;
    for (size_t i = 0; i < centres.size(); i++) {
        for (size_t j = i + 1; j < centres.size(); j++) {
            closest = std::min(closest, std::hypot(centres[j].x - centres[i].x, centres[j].y - centres[i].y));
        }
    }
    CHECK(closest >= 30.0f - 0.01f);
}

}  // namespace

TEST_CASE("marble_mania: idle marbles never overlap at spawn or at release") {
    for (int count : {4, 16, 32, 104}) {
        CAPTURE(count);
        TestParty test(count, "marble_mania", 1);  // only for its clients
        MarbleManiaMap map(WORLD_MIN, WORLD_MAX, 4950.0f, 15.0f);
        std::vector<Client*> clients = test.players;
        clients.push_back(test.host);  // as Game::get_clients() hands them over, the host included
        map.CreatePlayers(clients);
        check_spread(map, count, "at spawn");
        map.StartPhysicsSimulation();
        check_spread(map, count, "at release");
    }
}
