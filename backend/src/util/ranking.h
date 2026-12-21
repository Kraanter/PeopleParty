#ifndef PEOPLEPARTY_BACKEND_RANKING_H
#define PEOPLEPARTY_BACKEND_RANKING_H

#include <algorithm>
#include <utility>
#include <vector>

class Client;

// A minigame's placements, the shape Game::update_leaderboard takes: standard competition ranking
// ("1224"). `items` are sorted best-first by `better`, which must be a strict weak ordering (never
// true for two equal items); items that are equivalent under it share a placement. The sort is
// stable, so equal items keep their input order. `client_of(item)` returns the item's Client*.
template <typename T, typename ClientOf, typename Better>
std::vector<std::pair<Client*, int>> rank_by(std::vector<T> items, ClientOf client_of, Better better)
{
    std::stable_sort(items.begin(), items.end(), better);

    std::vector<std::pair<Client*, int>> result;
    result.reserve(items.size());
    for (std::size_t i = 0; i < items.size(); i++) {
        // Sorted, so items[i - 1] is never worse: equal unless it is strictly better
        const bool tied = i > 0 && !better(items[i - 1], items[i]);
        const int placement = tied ? result.back().second : static_cast<int>(i) + 1;
        result.emplace_back(client_of(items[i]), placement);
    }
    return result;
}

#endif  // PEOPLEPARTY_BACKEND_RANKING_H
