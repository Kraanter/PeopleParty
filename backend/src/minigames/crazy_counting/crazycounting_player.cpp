//
// Created by itssiem on 5/16/24.
//

#include <cstdlib>
#include "crazycounting_player.h"

CrazyCounting_Player::CrazyCounting_Player(Client* client, int target, std::int64_t now) {
    this->client = client;
    this->target = target;
    submitted = false;
    last_changed = now;
}

int CrazyCounting_Player::increment_count(std::int64_t now) {
    if (submitted) return count;
    count++;
    last_changed = now;
    return count;
}

int CrazyCounting_Player::decrement_count(std::int64_t now) {
    if (submitted || count < 1) return count;
    count--;
    last_changed = now;
    return count;
}

int CrazyCounting_Player::get_count() {
    return count;
}

void CrazyCounting_Player::submit(std::int64_t now) {
    submitted = true;
    last_changed = now;
}

bool CrazyCounting_Player::operator<(const CrazyCounting_Player &other) const {
    if (abs(count - target) != abs(other.count - other.target)) {
        return abs(count - target) < abs(other.count - other.target);
    }
    if (submitted != other.submitted) {
        return submitted;
    }
    if (last_changed != other.last_changed) {
        return last_changed < other.last_changed;
    }
    // Equal players: a strict weak ordering (rank_by gives them the same placement)
    return false;
}

