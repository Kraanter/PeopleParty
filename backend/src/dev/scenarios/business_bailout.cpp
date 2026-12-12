#include "scenarios.h"

namespace business_bailout {

BuildPayload bail() {
    return build_payload<BusinessBailoutPlayerInputPayload>([](flatbuffers::FlatBufferBuilder& b, const ScenarioContext&) {
        return CreateBusinessBailoutPlayerInputPayload(b, true);
    });
}

}  // namespace business_bailout

// The crash comes 15–50 s in, so bails at 3, 6 and 9 s always land before it. The value at each
// bail comes from the seeded path, so the order of Ann, Bob and Cat is the seed's; Dan never bails
// (0) and is last.
Scenario business_bailout_basic() {
    Scenario s;
    s.name = "business_bailout_basic";
    s.game = "business_bailout";
    s.seed = 2026;
    s.players = {"Ann", "Bob", "Cat", "Dan"};
    s.inputs = {
        {.player = 0, .at = 3000, .build = business_bailout::bail()},
        {.player = 1, .at = 6000, .build = business_bailout::bail()},
        {.player = 2, .at = 9000, .build = business_bailout::bail()},
    };
    // Recorded with PP_SCENARIO_PRINT=1 (macOS arm64, seed 2026)
    s.expected_placements = {{"Cat", 1}, {"Bob", 2}, {"Ann", 3}, {"Dan", 4}};
    return s;
}
