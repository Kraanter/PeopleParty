#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "../src/client.h"
#include "../src/util/ranking.h"

namespace {
struct Score {
    Client* client;
    int points;
    int time;
};

auto client_of = [](const Score& s) { return s.client; };
auto more_points = [](const Score& a, const Score& b) { return a.points > b.points; };
}

TEST_CASE("rank_by: equal items share a placement, the next one skips (1224)") {
    Client a, b, c, d;
    std::vector<Score> scores = {{&a, 10, 0}, {&b, 30, 0}, {&c, 20, 0}, {&d, 20, 0}};

    auto result = rank_by(scores, client_of, more_points);
    REQUIRE_EQ(result.size(), 4);
    CHECK_EQ(result[0], std::make_pair(&b, 1));
    CHECK_EQ(result[1], std::make_pair(&c, 2));
    CHECK_EQ(result[2], std::make_pair(&d, 2));
    CHECK_EQ(result[3], std::make_pair(&a, 4));
}

TEST_CASE("rank_by: the sort is stable, and a tie-break comparator splits ties") {
    Client a, b, c;
    std::vector<Score> scores = {{&a, 5, 300}, {&b, 5, 100}, {&c, 5, 200}};

    // Equal under the comparator: input order kept, everyone first
    auto tied = rank_by(scores, client_of, more_points);
    CHECK_EQ(tied[0], std::make_pair(&a, 1));
    CHECK_EQ(tied[1], std::make_pair(&b, 1));
    CHECK_EQ(tied[2], std::make_pair(&c, 1));

    // Points descending, then time ascending
    auto split = rank_by(scores, client_of, [](const Score& x, const Score& y) {
        if (x.points != y.points) return x.points > y.points;
        return x.time < y.time;
    });
    CHECK_EQ(split[0], std::make_pair(&b, 1));
    CHECK_EQ(split[1], std::make_pair(&c, 2));
    CHECK_EQ(split[2], std::make_pair(&a, 3));
}

TEST_CASE("rank_by: one item ranks first, no items rank nobody") {
    Client a;
    auto one = rank_by(std::vector<Score>{{&a, 0, 0}}, client_of, more_points);
    REQUIRE_EQ(one.size(), 1);
    CHECK_EQ(one[0], std::make_pair(&a, 1));

    CHECK(rank_by(std::vector<Score>{}, client_of, more_points).empty());
}
