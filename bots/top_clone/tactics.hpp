#pragma once


namespace bot {

struct HarvestKernel {
    std::array<int, 64 * 64> seen_at{};
    std::array<int, 64 * 64> visited_at{};

    unswbc::Direction choose(unswbc::Controller const& ct, int round,
                             unswbc::Direction fallback) {
        auto const [width, height] = unswbc::game->get_map_size();
        for (auto const& tile : ct.get_tiles()) seen_at[tile.position.y * 64 + tile.position.x] = round + 1;
        auto const origin = ct.get_position();
        visited_at[origin.y * 64 + origin.x] = round + 1;
        struct Path { int cost; unswbc::Direction first; };
        auto route = [&](unswbc::Position goal) -> std::optional<Path> {
            struct Node {
                int estimate, cost; unswbc::Position p; unswbc::Direction first;
                bool operator<(Node const& other) const { return estimate > other.estimate; }
            };
            std::priority_queue<Node> open;
            std::unordered_map<unswbc::Position, int, unswbc::PositionHash> cost;
            open.push({grid_distance(origin, goal), 0, origin, ct.get_dir()});
            cost[origin] = 0;
            while (!open.empty()) {
                auto n = open.top(); open.pop();
                if (n.p == goal && n.cost) return Path{n.cost, n.first};
                auto const* tile = ct.get_tile(n.p);
                if (!tile) continue;
                for (auto d : directions(ct.get_dir())) {
                    if (!tile->get_edge(d).is_passable() || tile->get_edge(d).is_portal()) continue;
                    if (!n.cost && (d == ct.get_dir().get_opposite() || !traffic_safe_step(ct, d))) continue;
                    auto const p = n.p.add_dir(d);
                    auto const* next = ct.get_tile(p);
                    if (!next || next->get_dragon()) continue;
                    auto [it, fresh] = cost.emplace(p, n.cost + 1);
                    if (!fresh && it->second <= n.cost + 1) continue;
                    it->second = n.cost + 1;
                    open.push({n.cost + 1 + grid_distance(p, goal), n.cost + 1, p, n.cost ? n.first : d});
                }
            }
            return std::nullopt;
        };
        auto best = fallback;
        int best_time = std::numeric_limits<int>::max();
        for (auto const& tile : ct.get_tiles()) {
            if (tile.get_dragon() || (!tile.has_pearl() && (tile.get_pearl_time() < 0 || tile.get_pearl_time() > 6))) continue;
            auto path = route(tile.position);
            if (!path) continue;
            int time = std::max(path->cost, tile.has_pearl() ? 0 : tile.get_pearl_time());
            for (auto const& t : ct.get_tiles()) {
                auto const* part = t.get_dragon();
                if (part && part->is_head() && part->get_id() != ct.get_id()
                    && grid_distance(t.position, tile.position) < path->cost) { time += 4; break; }
            }
            if (time < best_time) { best_time = time; best = path->first; }
        }
#ifdef FIELD_KERNEL
        // Independent experiment: choose a field of near-future opportunities,
        // not just one earliest pearl or the largest unexplored boundary.
        int field_score = 0;
        for (auto const& goal : ct.get_tiles()) {
            if (goal.get_dragon()) continue;
            auto path = route(goal.position);
            if (!path) continue;
            int score = 0;
            for (auto const& food : ct.get_tiles()) {
                if (food.get_dragon()) continue;
                int const countdown = food.has_pearl() ? 0 : food.get_pearl_time();
                if (countdown < 0 || countdown > 80) continue;
                int const arrival = std::max(path->cost + grid_distance(goal.position, food.position), countdown);
                score += 10000 / ((arrival + 2) * (arrival + 2));
            }
            if (score > field_score) { field_score = score; best = path->first; }
        }
        if (field_score > 0) return best;
#else
        if (best_time <= 6) return best;
#endif
        int best_gain = std::numeric_limits<int>::min();
        for (auto const& tile : ct.get_tiles()) {
            if (tile.get_dragon() || !vision_edge(origin, tile.position)) continue;
            auto path = route(tile.position);
            if (!path) continue;
            int gain = 0;
            for (int dy = -3; dy <= 3; ++dy) for (int dx = -3; dx <= 3; ++dx) {
                int const x = (tile.position.x + dx + width) % width;
                int const y = (tile.position.y + dy + height) % height;
                int const seen = seen_at[y * 64 + x];
                gain += seen ? std::min(40, round + 1 - seen) : 40;
            }
            gain -= 10 * path->cost;
            int const visited = visited_at[tile.position.y * 64 + tile.position.x];
            if (visited) gain -= 12 * std::max(0, 30 - (round + 1 - visited));
            for (auto const& t : ct.get_tiles()) {
                auto const* part = t.get_dragon();
                if (part && part->is_head() && part->get_team() == ct.get_team() && part->get_id() != ct.get_id())
                    gain -= 20 * std::max(0, 4 - grid_distance(tile.position, t.position));
            }
            if (gain > best_gain) { best_gain = gain; best = path->first; }
        }
        return best;
    }
};


std::optional<std::vector<unswbc::Direction>> escape_sprint(unswbc::Controller const& ct)
{
    if (ct.get_length() < 5) return std::nullopt;
    auto const ordered = directions(ct.get_dir());
    if (std::any_of(ordered.begin(), ordered.end(), [&](auto d) { return traffic_safe_step(ct, d); }))
        return std::nullopt;
    std::optional<std::vector<unswbc::Direction>> best;
    int best_exits = 0;
    auto search = [&](auto&& self, unswbc::Position p, std::vector<unswbc::Direction> path) -> void {
        if (path.size() >= 3) return;
        auto const* here = ct.get_tile(p);
        if (!here) return;
        auto const facing = path.empty() ? ct.get_dir() : path.back();
        for (auto d : directions(facing)) {
            if (d == facing.get_opposite() || !here->get_edge(d).is_passable()
                || here->get_edge(d).is_portal()) continue;
            auto const next = p.add_dir(d);
            auto const* dest = ct.get_tile(next);
            if (!dest || dest->get_dragon()) continue;
            auto previous = ct.get_position();
            bool repeated = next == previous;
            for (auto step : path) { previous = previous.add_dir(step); repeated |= next == previous; }
            if (repeated) continue;
            auto steps = path; steps.push_back(d);
            bool threatened = false;
            for (auto const& tile : ct.get_tiles()) {
                auto const* part = tile.get_dragon();
                if (part && part->is_head() && part->get_team() != ct.get_team()
                    && grid_distance(next, tile.position) <= 2) threatened = true;
            }
            int exits = safe_exits(ct, next, d);
            if (steps.size() >= 2 && !threatened && exits > best_exits) { best = steps; best_exits = exits; }
            self(self, next, std::move(steps));
        }
    };
    search(search, ct.get_position(), {});
    return best;
}
} // namespace bot
