#ifndef PEOPLEPARTY_BACKEND_RANDOM_H
#define PEOPLEPARTY_BACKEND_RANDOM_H

#include <cmath>
#include <cstdint>
#include <iterator>
#include <random>
#include <utility>

// The one random source for game logic: minigames, their maps and entities, the minigame queue and
// party ids. Everything runs on the loop thread, so it needs no lock.
//
// Every helper here works from raw std::mt19937 output, whose sequence the C++ standard fixes.
// Never use std::*_distribution, std::shuffle or std::sample in game code: their algorithms differ
// between libc++ (macOS) and libstdc++ (the Docker image), so one seed would play a different game
// on each. Phase 2c's scenarios rely on pp::seed() reproducing a game.
//
// Not for secrets: session tokens draw from std::random_device directly (client.cpp), because a
// seedable generator would make them predictable.
namespace pp {

inline std::mt19937& rng()
{
    static std::mt19937 engine{std::random_device{}()};
    return engine;
}

// Restarts the sequence: the same seed gives the same draws, on every platform
inline void seed(std::uint32_t value) { rng().seed(value); }

// Uniform in [0, n), n > 0, without modulo bias
inline std::uint32_t random_below(std::uint32_t n)
{
    // 2^32 mod n: raw values below it would make the low results more likely
    const std::uint32_t threshold = static_cast<std::uint32_t>(-n) % n;
    while (true) {
        const auto raw = static_cast<std::uint32_t>(rng()());
        if (raw >= threshold) return raw % n;
    }
}

// Uniform in [lo, hi], both inclusive (lo <= hi)
inline int random_int(int lo, int hi)
{
    const std::uint64_t span = static_cast<std::uint64_t>(static_cast<std::int64_t>(hi) - lo) + 1;
    if (span > UINT32_MAX) {
        return static_cast<int>(static_cast<std::int64_t>(lo) + static_cast<std::uint32_t>(rng()()));
    }
    return static_cast<int>(static_cast<std::int64_t>(lo) + random_below(static_cast<std::uint32_t>(span)));
}

// Uniform in [0, 1), with 53 random bits
inline double random_unit()
{
    const std::uint32_t a = static_cast<std::uint32_t>(rng()()) >> 5;  // 27 bits
    const std::uint32_t b = static_cast<std::uint32_t>(rng()()) >> 6;  // 26 bits
    return (a * 67108864.0 + b) * (1.0 / 9007199254740992.0);
}

// Uniform in [lo, hi)
inline float random_float(float lo, float hi)
{
    const float value = static_cast<float>(lo + (static_cast<double>(hi) - lo) * random_unit());
    // Rounding to float can land on hi itself
    return (value < hi || !(hi > lo)) ? value : std::nextafter(hi, lo);
}

// Normally distributed (Box–Muller). std::log/std::cos may differ in the last bit between C
// libraries, so round the result before it decides anything a test compares across platforms.
inline double random_normal(double mean, double stddev)
{
    const double u1 = 1.0 - random_unit();  // (0, 1]: log(0) is undefined
    const double u2 = random_unit();
    constexpr double two_pi = 6.283185307179586476925286766559;
    return mean + stddev * std::sqrt(-2.0 * std::log(u1)) * std::cos(two_pi * u2);
}

// Fisher–Yates over a random-access range
template <typename RandomIt>
void shuffle(RandomIt first, RandomIt last)
{
    const auto n = last - first;
    for (auto i = n - 1; i > 0; --i) {
        const auto j = static_cast<decltype(i)>(random_below(static_cast<std::uint32_t>(i + 1)));
        using std::swap;
        swap(first[i], first[j]);
    }
}

}  // namespace pp

#endif  // PEOPLEPARTY_BACKEND_RANDOM_H
