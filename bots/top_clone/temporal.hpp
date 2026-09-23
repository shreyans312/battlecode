#pragma once

namespace bot {
// Receding-horizon harvest experiment. No resources survive between turns.
// ponytail: other bodies stay fixed for eight rounds; replan each turn instead
// of pretending an unobserved opponent policy is known.
std::optional<unswbc::Direction> temporal_harvest(unswbc::Controller const& ct)
{
#ifndef TEMPORAL_HORIZON
#define TEMPORAL_HORIZON 8
#endif
    constexpr int horizon = TEMPORAL_HORIZON, width = 24;
    auto const& tiles = ct.get_tiles();
    int const n = static_cast<int>(tiles.size());
    if (n > 49 || ct.get_length() > 8) return std::nullopt;
    auto index = [&](unswbc::Position p) {
        auto it = ct.vision.tiles_by_position.find(p);
        return it == ct.vision.tiles_by_position.end() ? -1 : static_cast<int>(it->second);
    };
    struct State {
        std::array<int, 8 + horizon> body{};
        int length = 0, earned = 0, rank = 0;
        std::uint64_t pearls = 0, ticked = 0;
        unswbc::Direction first = unswbc::Direction::NORTH, facing = unswbc::Direction::NORTH;
    };
    State initial;
    initial.body[0] = index(ct.get_position());
    if (initial.body[0] < 0) return std::nullopt;
    initial.length = 1;
    initial.facing = ct.get_dir();
    // Body-segment directions point toward the preceding segment. A portal
    // or missing segment makes reconstruction ambiguous: retain baseline.
    while (initial.length < ct.get_length()) {
        int next = -1;
        for (int i = 0; i < n; ++i) {
            auto const* part = tiles[i].get_dragon();
            if (!part || part->is_head() || part->get_id() != ct.get_id()) continue;
            if (std::find(initial.body.begin(), initial.body.begin() + initial.length, i)
                != initial.body.begin() + initial.length) continue;
            auto const& edge = tiles[i].get_edge(part->get_dir());
            if (!edge.is_passable() || edge.is_portal()) continue;
            if (tiles[i].position.add_dir(part->get_dir()) == tiles[initial.body[initial.length - 1]].position) {
                if (next != -1) return std::nullopt;
                next = i;
            }
        }
        if (next < 0) return std::nullopt;
        initial.body[initial.length++] = next;
    }
    std::array<std::array<int, 4>, 49> edges;
    auto const dirs = unswbc::Direction::get_direction_list();
    for (int i = 0; i < n; ++i) {
        if (tiles[i].has_pearl()) initial.pearls |= 1ULL << i;
        for (int d = 0; d < 4; ++d) {
            auto const& edge = tiles[i].get_edge(dirs[d]);
            edges[i][d] = !edge.is_passable() || edge.is_portal() ? -1 : index(tiles[i].position.add_dir(dirs[d]));
        }
    }
    std::vector<State> beam{initial};
    for (int depth = 0; depth < horizon; ++depth) {
        std::vector<State> next;
        next.reserve(width * 3);
        for (auto state : beam) {
            std::uint64_t occupied = 0;
            for (int b = 0; b < state.length; ++b) occupied |= 1ULL << state.body[b];
            for (int i = 0; i < n; ++i) {
                auto const bit = 1ULL << i;
                int const countdown = tiles[i].get_pearl_time();
                if (countdown <= 0 || countdown > depth || (state.ticked & bit)) continue;
                state.ticked |= bit;
                auto const* part = tiles[i].get_dragon();
                if (!(occupied & bit) && (!part || part->get_id() == ct.get_id())) state.pearls |= bit;
            }
            for (int d = 0; d < 4; ++d) {
                if (dirs[d] == state.facing.get_opposite()) continue;
                int const dest = edges[state.body[0]][d];
                if (dest < 0 || (occupied & (1ULL << dest))) continue; // tail is not free yet
                auto const* part = tiles[dest].get_dragon();
                if (part && part->get_id() != ct.get_id()) continue;
                if (!depth && !traffic_safe_step(ct, dirs[d])) continue;
                auto child = state;
                bool const eats = state.pearls & (1ULL << dest);
                child.length += eats;
                for (int b = child.length - 1; b > 0; --b) child.body[b] = state.body[b - 1];
                child.body[0] = dest;
                child.pearls &= ~(1ULL << dest);
                child.facing = dirs[d];
                if (!depth) child.first = dirs[d];
                child.earned += eats ? 100 * (horizon - depth) : 0;
                int soonest = horizon;
                for (int i = 0; i < n; ++i) {
                    int const countdown = tiles[i].get_pearl_time();
                    bool const available = child.pearls & (1ULL << i);
                    if (!available && (countdown <= depth || countdown > horizon || (child.ticked & (1ULL << i)))) continue;
                    int const arrival = std::max(grid_distance(tiles[dest].position, tiles[i].position),
                        available ? 0 : countdown - depth);
                    soonest = std::min(soonest, arrival);
                }
                child.rank = child.earned - 10 * soonest;
                next.push_back(child);
            }
        }
        if (next.empty()) return std::nullopt;
        std::stable_sort(next.begin(), next.end(), [](auto const& a, auto const& b) { return a.rank > b.rank; });
        if (next.size() > width) next.resize(width);
        beam = std::move(next);
    }
    return beam.front().earned > 0 ? std::optional(beam.front().first) : std::nullopt;
}
} // namespace bot
