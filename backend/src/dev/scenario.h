#ifndef PEOPLEPARTY_BACKEND_SCENARIO_H
#define PEOPLEPARTY_BACKEND_SCENARIO_H

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "../flatbuffer/messageClass_generated.h"
#include "../minigames/minigame.h"

class Client;

// A scenario: one minigame played by scripted bots that live inside the backend, from a fixed seed,
// with timed inputs and the placements it should produce. The same scenario runs headless in Tests
// (tests/scenario-test.cpp) and live in a dev backend (PP_SCENARIO=<name>) while the real host page
// watches. See docs/backend-infrastructure-plan.md, Phase 2c.

// What a bot's input may read when it is sent: the running minigame (through its public answer
// accessors, e.g. Unscrambled_MiniGame::correct_guess) and the bot itself
struct ScenarioContext {
    MiniGame& minigame;
    Client& bot;
};

// Builds one MiniGame message's payload for a bot
using BuildPayload = std::function<flatbuffers::Offset<MiniGamePayloadType>(flatbuffers::FlatBufferBuilder&, const ScenarioContext&)>;

struct ScenarioInput {
    int player = 0;      // index into Scenario::players
    int round = 0;       // 0 = timed from the PLAYING start; N = from the tick round N starts (MiniGame::round_number)
    int at = 0;          // ms after that anchor
    BuildPayload build;
    // How many times to send it, back to back at the same time; empty = once. May read the game,
    // e.g. CrazyCounting's "press Increase up to the target".
    std::function<int(const ScenarioContext&)> times;
};

struct Scenario {
    std::string name;                 // e.g. "launch_party_basic"
    std::string game;                 // snake_case minigame key (the backend folder name)
    std::uint32_t seed = 1;           // pp::seed, set right before the minigame is constructed
    // The bots, in this order, as a person types them (e.g. "Zoë 🎉"). The director creates each
    // bot with browser_path_encode(name), the form the join path stores; placements use these names.
    std::vector<std::string> players;
    std::vector<ScenarioInput> inputs;
    std::vector<std::pair<std::string, int>> expected_placements; // name → placement
    // Box2D or float-heavy: exact placements (and "every input sent") are only checked on the
    // platform they were recorded on, see SCENARIO_RECORDING_PLATFORM
    bool physics = false;
    // The script gives expected_placements whatever the seed (inputs read the answers from the
    // running game): tests/scenario-test.cpp also plays it with a few other seeds
    bool any_seed = false;
};

// A name as the backend stores it after a real join: the browser percent-encodes the WebSocket
// URL's path (frontend confettiStore.ts join: `/join/${roomId}/${name}`), so spaces and non-ASCII
// arrive as %XX (UTF-8, uppercase hex). Plain ASCII names come back unchanged.
std::string browser_path_encode(std::string_view name);

// The crowd roster (docs/ui-requirements.md §2): 16 names that cover the worst cases the name
// policy allows, in this order. A `<game>_crowd` scenario plays the first min(16, max_players).
const std::vector<std::string>& crowd_roster();
// The first `count` roster names
std::vector<std::string> crowd_players(int count);

// Where physics scenarios' placements were recorded. Floating point can differ elsewhere (FMA
// contraction, libm), so a physics game may take another path there.
#if defined(__APPLE__) && defined(__aarch64__)
inline constexpr bool SCENARIO_RECORDING_PLATFORM = true;
#else
inline constexpr bool SCENARIO_RECORDING_PLATFORM = false;
#endif

// A BuildPayload for payload table T: `make(builder, ctx)` returns the Offset<T>, which is wrapped
// with the matching union tag (wrap_minigame_payload)
template <typename T, typename Make>
BuildPayload build_payload(Make make)
{
    return [make](flatbuffers::FlatBufferBuilder& builder, const ScenarioContext& ctx) {
        flatbuffers::Offset<T> payload = make(builder, ctx);
        return wrap_minigame_payload<T>(builder, ctx.minigame.get_camel_case_name(), payload);
    };
}

// The shared joystick (JoystickDataPayload / JoystickEventPayload), as a phone sends it
inline BuildPayload joystick(float x, float y)
{
    return build_payload<JoystickDataPayload>([x, y](flatbuffers::FlatBufferBuilder& b, const ScenarioContext&) {
        return CreateJoystickDataPayload(b, x, y);
    });
}

inline BuildPayload joystick_event(JoystickEventType type)
{
    return build_payload<JoystickEventPayload>([type](flatbuffers::FlatBufferBuilder& b, const ScenarioContext&) {
        return CreateJoystickEventPayload(b, type);
    });
}

inline BuildPayload joystick_start() { return joystick_event(JoystickEventType_Start); }
inline BuildPayload joystick_stop() { return joystick_event(JoystickEventType_Stop); }

#endif //PEOPLEPARTY_BACKEND_SCENARIO_H
