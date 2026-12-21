#include "frame_recorder.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <system_error>
#include <tuple>

#include "../client.h"
#include "../game.h"
#include "../util/flatbuffer/flatbuffer_message_builder.h"

namespace {

std::string base64(const std::string& bytes) {
    static const char* ALPHABET = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve((bytes.size() + 2) / 3 * 4);
    size_t i = 0;
    for (; i + 2 < bytes.size(); i += 3) {
        unsigned n = (unsigned char)bytes[i] << 16 | (unsigned char)bytes[i + 1] << 8 | (unsigned char)bytes[i + 2];
        out += ALPHABET[n >> 18 & 63];
        out += ALPHABET[n >> 12 & 63];
        out += ALPHABET[n >> 6 & 63];
        out += ALPHABET[n & 63];
    }
    if (i < bytes.size()) {
        unsigned n = (unsigned char)bytes[i] << 16;
        if (i + 1 < bytes.size()) n |= (unsigned char)bytes[i + 1] << 8;
        out += ALPHABET[n >> 18 & 63];
        out += ALPHABET[n >> 12 & 63];
        out += i + 1 < bytes.size() ? ALPHABET[n >> 6 & 63] : '=';
        out += '=';
    }
    return out;
}

// A JSON string literal. UTF-8 passes through; quotes, backslashes and control characters are escaped.
std::string quoted(const std::string& text) {
    static const char* HEX = "0123456789abcdef";
    std::string out = "\"";
    for (unsigned char c : text) {
        if (c == '"' || c == '\\') {
            out += '\\';
            out += (char)c;
        } else if (c < 0x20) {
            out += "\\u00";
            out += HEX[c >> 4];
            out += HEX[c & 15];
        } else {
            out += (char)c;
        }
    }
    return out + "\"";
}

// The most bytes in any window (t - 1000, t] over (time, size) pairs sorted by time
std::int64_t peak_per_second(const std::vector<std::pair<std::int64_t, int>>& sized) {
    std::int64_t peak = 0;
    std::int64_t window = 0;
    size_t first = 0;
    for (size_t i = 0; i < sized.size(); i++) {
        window += sized[i].second;
        while (sized[first].first <= sized[i].first - 1000) window -= sized[first++].second;
        peak = std::max(peak, window);
    }
    return peak;
}

}  // namespace

bool FrameScreen::operator<(const FrameScreen& other) const {
    return std::tie(type, sub, state, stage, round_stage, round) <
           std::tie(other.type, other.sub, other.state, other.stage, other.round_stage, other.round);
}

int FrameRecorder::intern(const FrameScreen& screen) {
    auto [it, inserted] = screen_index.try_emplace(screen, (int)screens_.size());
    if (inserted) screens_.push_back(screen);
    return it->second;
}

FrameScreen FrameRecorder::screen_of(const std::string& bytes, GameState* state) {
    FrameScreen screen;
    const Message* message = GetMessage(bytes.data());
    screen.type = EnumNameMessageType(message->type());

    if (auto minigame_frame = message->payload_as_MiniGamePayloadType()) {
        screen.sub = EnumNameGameStateType(minigame_frame->gamestatetype());
        screen.round = minigame_frame->round();
        if (camel_name_.empty() && minigame_frame->minigame() != nullptr) camel_name_ = minigame_frame->minigame()->str();
    } else if (auto prep = message->payload_as_PartyPrepPayloadType()) {
        screen.sub = EnumNamePartyPrepType(prep->partypreptype());
    } else if (auto leaderboard = message->payload_as_LeaderboardPayloadType()) {
        screen.sub = EnumNameLeaderboardType(leaderboard->leaderboardtype());
    }

    if (dynamic_cast<PartyPrep*>(state) != nullptr) {
        screen.state = "PartyPrep";
    } else if (dynamic_cast<Leaderboard*>(state) != nullptr) {
        screen.state = "Leaderboard";
    } else if (auto minigame = dynamic_cast<MiniGame*>(state)) {
        screen.state = "MiniGame";
        screen.stage = stage_name(minigame->stage());
        if (const char* round_stage = minigame->round_stage_name()) screen.round_stage = round_stage;
    }
    return screen;
}

void FrameRecorder::record(const Client* to, const std::string& bytes, std::int64_t t, GameState* state) {
    auto [it, first_frame] = recipients_.try_emplace(to->client_id);
    RecordedRecipient& recipient = it->second;
    if (first_frame) {
        recipient.client_id = to->client_id;
        recipient.name = to->name;
        recipient.host = to->isHost;
        // What websocket.cpp sends when the socket opens, before any party frame
        std::string ack = to->isHost
                              ? FlatbufferMessageBuilder::buildHostMessage(to->party->party_id, to->session_token)
                              : FlatbufferMessageBuilder::buildJoinMessage(to->session_token);
        recipient.frames.push_back({t, intern(screen_of(ack, state)), ack});
    }
    recipient.frames.push_back({t, intern(screen_of(bytes, state)), bytes});
}

std::vector<RecipientStats> FrameRecorder::stats() const {
    std::vector<RecipientStats> result;
    for (const auto& [id, recipient] : recipients_) {
        RecipientStats stats;
        stats.name = recipient.name;
        stats.host = recipient.host;

        std::vector<std::pair<std::int64_t, int>> sized;
        std::int64_t minigame_bytes = 0;
        std::int64_t minigame_first = -1;
        std::int64_t minigame_last = -1;
        for (const RecordedFrame& frame : recipient.frames) {
            int size = (int)frame.bytes.size();
            stats.frames++;
            stats.bytes += size;
            stats.largest_frame = std::max(stats.largest_frame, size);
            // The lobby isn't counted in the peak: the bots all join in one virtual instant
            if (screens_[frame.screen].state != "PartyPrep") sized.emplace_back(frame.t, size);
            if (screens_[frame.screen].type == "MiniGame") {
                minigame_bytes += size;
                if (minigame_first < 0) minigame_first = frame.t;
                minigame_last = frame.t;
            }
        }
        stats.peak_per_second = peak_per_second(sized);
        if (minigame_last > minigame_first) {
            stats.mean_per_second = minigame_bytes * 1000.0 / (double)(minigame_last - minigame_first);
        }
        result.push_back(stats);
    }
    return result;
}

std::int64_t FrameRecorder::party_peak_per_second() const {
    std::vector<std::pair<std::int64_t, int>> sized;
    for (const auto& [id, recipient] : recipients_) {
        for (const RecordedFrame& frame : recipient.frames) {
            if (screens_[frame.screen].state != "PartyPrep") sized.emplace_back(frame.t, (int)frame.bytes.size());
        }
    }
    std::stable_sort(sized.begin(), sized.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    return peak_per_second(sized);
}

bool FrameRecorder::write_json(const std::string& path, const FixtureInfo& info) const {
    std::error_code error;
    std::filesystem::path file(path);
    if (file.has_parent_path()) std::filesystem::create_directories(file.parent_path(), error);
    if (error) return false;

    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) return false;

    out << "{\n";
    out << "  \"scenario\": " << quoted(info.scenario) << ",\n";
    out << "  \"game\": " << quoted(info.game) << ",\n";
    out << "  \"camel\": " << quoted(camel_name_) << ",\n";
    out << "  \"fixture\": " << quoted(info.fixture) << ",\n";
    out << "  \"local_only\": " << (info.local_only ? "true" : "false") << ",\n";
    out << "  \"seed\": " << info.seed << ",\n";
    out << "  \"party_id\": " << info.party_id << ",\n";

    out << "  \"placements\": [";
    for (size_t i = 0; i < info.placements.size(); i++) {
        out << (i ? ", " : "") << "{\"name\": " << quoted(info.placements[i].first)
            << ", \"placement\": " << info.placements[i].second << "}";
    }
    out << "],\n";

    out << "  \"screens\": [\n";
    for (size_t i = 0; i < screens_.size(); i++) {
        const FrameScreen& s = screens_[i];
        out << "    {\"type\": " << quoted(s.type) << ", \"sub\": " << quoted(s.sub) << ", \"state\": " << quoted(s.state)
            << ", \"stage\": " << quoted(s.stage) << ", \"round_stage\": " << quoted(s.round_stage)
            << ", \"round\": " << s.round << "}" << (i + 1 < screens_.size() ? "," : "") << "\n";
    }
    out << "  ],\n";

    out << "  \"recipients\": [\n";
    size_t written = 0;
    for (const auto& [id, recipient] : recipients_) {
        out << "    {\"role\": " << quoted(recipient.host ? "host" : "player") << ", \"name\": " << quoted(recipient.name);
        auto player = info.players.find(id);
        if (player != info.players.end()) {
            out << ", \"typed\": " << quoted(player->second.typed) << ", \"roster_index\": " << player->second.roster_index
                << ", \"placement\": " << player->second.placement << ", \"inputs\": [";
            const auto& inputs = player->second.inputs;
            for (size_t i = 0; i < inputs.size(); i++) {
                out << (i ? ", " : "") << "[" << inputs[i].first << ", " << inputs[i].second << "]";
            }
            out << "]";
        }
        out << ",\n     \"frames\": [";
        for (size_t i = 0; i < recipient.frames.size(); i++) {
            const RecordedFrame& frame = recipient.frames[i];
            out << (i ? ",\n       " : "\n       ") << "[" << frame.t << ", " << frame.screen << ", \"" << base64(frame.bytes)
                << "\"]";
        }
        out << "]}" << (++written < recipients_.size() ? "," : "") << "\n";
    }
    out << "  ]\n}\n";

    return out.good();
}
