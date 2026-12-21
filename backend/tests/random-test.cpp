#include <doctest/doctest.h>

#include <algorithm>
#include <cstdint>
#include <numeric>
#include <vector>

#include "../src/util/random.h"

TEST_CASE("pp::seed: the same seed gives the same draws") {
    auto draw = [] {
        std::vector<double> values;
        for (int i = 0; i < 20; i++) values.push_back(pp::random_int(-1000, 1000));
        for (int i = 0; i < 20; i++) values.push_back(pp::random_unit());
        for (int i = 0; i < 20; i++) values.push_back(pp::random_float(-3.f, 3.f));
        std::vector<int> order(10);
        std::iota(order.begin(), order.end(), 0);
        pp::shuffle(order.begin(), order.end());
        values.insert(values.end(), order.begin(), order.end());
        return values;
    };

    pp::seed(1234);
    auto first = draw();
    pp::seed(1234);
    auto second = draw();
    CHECK_EQ(first, second);

    pp::seed(4321);
    CHECK_NE(draw(), first);
}

TEST_CASE("pp::seed: raw draws follow mt19937, whose sequence the standard fixes") {
    // The 10000th output of a default-seeded mt19937 is required to be 4123659995 ([rand.predef]).
    // pp's helpers only consume raw output, so this pins every platform to the same sequence.
    pp::seed(5489u);
    std::uint32_t value = 0;
    for (int i = 0; i < 10000; i++) value = static_cast<std::uint32_t>(pp::rng()());
    CHECK_EQ(value, 4123659995u);
}

TEST_CASE("pp::random_int, random_unit, random_float stay in range") {
    pp::seed(42);
    bool saw_lo = false;
    bool saw_hi = false;
    for (int i = 0; i < 2000; i++) {
        int value = pp::random_int(3, 7);
        REQUIRE(value >= 3);
        REQUIRE(value <= 7);
        saw_lo = saw_lo || value == 3;
        saw_hi = saw_hi || value == 7;

        double unit = pp::random_unit();
        REQUIRE(unit >= 0.0);
        REQUIRE(unit < 1.0);

        float f = pp::random_float(-0.5f, 0.5f);
        REQUIRE(f >= -0.5f);
        REQUIRE(f < 0.5f);
    }
    // Both bounds are inclusive
    CHECK(saw_lo);
    CHECK(saw_hi);

    CHECK_EQ(pp::random_int(5, 5), 5);
    int full = pp::random_int(INT32_MIN, INT32_MAX);  // a span of 2^32 must not overflow
    (void) full;
}

TEST_CASE("pp::shuffle is a permutation") {
    pp::seed(7);
    std::vector<int> values(50);
    std::iota(values.begin(), values.end(), 0);
    auto shuffled = values;
    pp::shuffle(shuffled.begin(), shuffled.end());
    CHECK_NE(shuffled, values);
    std::sort(shuffled.begin(), shuffled.end());
    CHECK_EQ(shuffled, values);

    // Empty and single-element ranges are fine
    std::vector<int> none;
    pp::shuffle(none.begin(), none.end());
    std::vector<int> one{9};
    pp::shuffle(one.begin(), one.end());
    CHECK_EQ(one[0], 9);
}
