#ifndef PEOPLEPARTY_BACKEND_MEMORYMIXER_MINI_GAME_H
#define PEOPLEPARTY_BACKEND_MEMORYMIXER_MINI_GAME_H

#include "../../flatbuffer/messageClass_generated.h"
#include "../round_minigame.h"
#include "memorymixer_player.h"
#include "memorymixer_card.h"
#include <cstdint>
#include <string>
#include <vector>

// The wire's MemoryMixerGridPayload.phase (0, 1, 2)
enum class MemoryMixer_Phase : std::uint8_t {
    MEMORISE = 0,   // every symbol shown
    GUESS = 1,      // the host shows the symbol to find, players tap a cell
    HIGHLIGHT = 2,  // the cells with that symbol light up for one tick, then the round result
};

// Elimination: memorise the grid, then tap a cell with the symbol shown. A wrong cell, or none,
// eliminates; the last player standing wins.
class MemoryMixer_MiniGame : public RoundMiniGame<MemoryMixer_Player> {
public:
    MemoryMixer_MiniGame(Game* game);
    std::vector<std::pair<Client *, int>> getMinigameResult() override;
    std::string get_display_name() override;
    std::string get_camel_case_name() override;
    std::string get_description() override;
    // Read by the dev scenarios (src/dev/scenarios)
    // Whether grid cell (x, y) holds the symbol players are looking for this round
    bool is_target_cell(int x, int y) const {
        return x >= 0 && x < (int)grid.size() && y >= 0 && y < (int)grid[x].size() && grid[x][y] == target_card;
    }
protected:
    void on_round_start(int round) override;
    void on_round_tick(int delta_time) override;
    void process_round_input(const MiniGamePayloadType* payload, Client* from) override;
    void on_round_end(int round) override;
    void send_round_result() override;
    void send_results() override;
    bool ranks_before(const MemoryMixer_Player& a, const MemoryMixer_Player& b) const override;
private:
    int remaining_time = 0; // ms left in the phase (the grid's time_left)
    int max_on_card;
    int grid_size;
    int max_correct;
    int unique_symbols;
    MemoryMixer_card target_card;
    MemoryMixer_Phase phase = MemoryMixer_Phase::MEMORISE;
    std::vector<std::vector<MemoryMixer_card>> grid;
    int memorise_time = 15 SECONDS;
    int guess_time = 10 SECONDS;
    // The last round's outcome, for the round result
    std::vector<std::string> correct_names;
    std::vector<std::string> wrong_names;
private:
    // The last round a player got right
    int finished_round(const MemoryMixer_Player& player) const;
    void set_round_difficulty(int round, double amount_of_players);
    void create_grid();
    void send_grid(bool highlight_correct);
    flatbuffers::Offset<MemoryMixerGridPayload> build_grid(flatbuffers::FlatBufferBuilder &builder, bool to_host, bool highlight_correct);
    void send_player_submitted(const MemoryMixer_Player& player, bool submitted);
};

#endif //PEOPLEPARTY_BACKEND_MEMORYMIXER_MINI_GAME_H
