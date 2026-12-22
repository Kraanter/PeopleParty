#ifndef PEOPLEPARTY_BACKEND_FRAME_RECORDER_H
#define PEOPLEPARTY_BACKEND_FRAME_RECORDER_H

#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

class Client;
class GameState;

// Records every frame each client of a scenario party receives (Party::send_message: the lobby, the
// minigame, the leaderboard, pauses), so a scenario run becomes a fixture the frontend visual suite
// replays without a backend (PP_SCENARIO_RECORD, tests/scenario-test.cpp). See
// docs/archive/test-infrastructure-plan.md, T1.

// What a frame showed when it was sent. Names, never enum integers: GameStateType and MessageType
// values depend on the order the schemas were built in.
struct FrameScreen {
    std::string type;         // MessageType: Host, Join, PartyPrep, MiniGame, Leaderboard, Pause, …
    std::string sub;          // GameStateType for a MiniGame frame, PartyPrepType or LeaderboardType for those
    std::string state;        // the current state: PartyPrep, MiniGame or Leaderboard
    std::string stage;        // MiniGameStage, while a minigame is the current state
    std::string round_stage;  // RoundStage, for a round game
    int round = 0;            // MiniGamePayloadType.round

    bool operator<(const FrameScreen& other) const;
};

struct RecordedFrame {
    std::int64_t t = 0;  // virtual ms (Game::clock_ms)
    int screen = 0;      // index into FrameRecorder::screens()
    std::string bytes;
};

struct RecordedRecipient {
    int client_id = 0;
    std::string name;  // as the backend stores it
    bool host = false;
    std::vector<RecordedFrame> frames;
};

// Playability numbers for one recipient (docs/ui-requirements.md §7 once the budgets are set)
struct RecipientStats {
    std::string name;
    bool host = false;
    int frames = 0;
    std::int64_t bytes = 0;
    int largest_frame = 0;
    std::int64_t peak_per_second = 0;  // most bytes in any 1 s window of virtual time, lobby excluded
    double mean_per_second = 0;        // MiniGame-frame bytes per second, first to last MiniGame frame
};

// The scenario-level facts a fixture carries beside the frames
struct FixtureInfo {
    struct Player {
        std::string typed;  // the plain name a person types into the join form
        int roster_index = 0;
        int placement = 0;
        std::vector<std::pair<std::int64_t, int>> inputs;  // [virtual ms, round] of each scripted input
    };
    std::string scenario;
    std::string game;     // the registry key
    std::string fixture;  // "basic" or "crowd"
    bool local_only = false;
    std::uint32_t seed = 0;
    int party_id = 0;
    std::vector<std::pair<std::string, int>> placements;  // plain name → placement
    std::map<int, Player> players;                        // by client_id
};

class FrameRecorder {
public:
    // A frame sent to `to` at virtual time `t` while `state` was current. A recipient's first frame
    // is preceded by its Host or Join ack, so a recording plays from the page's first socket message.
    void record(const Client* to, const std::string& bytes, std::int64_t t, GameState* state);

    const std::vector<FrameScreen>& screens() const { return screens_; }
    // By client_id: the host first, then the bots in roster order
    const std::map<int, RecordedRecipient>& recipients() const { return recipients_; }
    // The minigame() string of the first MiniGame frame (the frontend component folder)
    const std::string& camel_name() const { return camel_name_; }

    std::vector<RecipientStats> stats() const;
    // Most bytes the whole party received in any 1 s window, lobby excluded: the server's egress
    // for this party (a scenario's bots all join in one virtual instant, which no real party does)
    std::int64_t party_peak_per_second() const;

    // Writes the fixture JSON (frames base64). False when the file can't be written.
    bool write_json(const std::string& path, const FixtureInfo& info) const;

private:
    int intern(const FrameScreen& screen);
    FrameScreen screen_of(const std::string& bytes, GameState* state);

    std::vector<FrameScreen> screens_;
    std::map<FrameScreen, int> screen_index;
    std::map<int, RecordedRecipient> recipients_;
    std::string camel_name_;
};

#endif //PEOPLEPARTY_BACKEND_FRAME_RECORDER_H
