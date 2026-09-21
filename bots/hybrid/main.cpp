#include "helper.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <limits>
#include <optional>
#include <queue>
#include <unordered_set>

namespace bot {

struct Score {
    bool alive;
    int longest;
    int total;
};

constexpr bool better(Score a, Score b)
{
    if (a.alive != b.alive) return a.alive;
    if (a.longest != b.longest) return a.longest > b.longest;
    return a.total > b.total;
}

constexpr bool can_sprint(int length, int steps)
{
    return steps >= 1 && steps < length;
}

constexpr bool can_split(int length, int child_size, int units, int unit_limit)
{
    return child_size >= 2 && length - child_size >= 2 && units < unit_limit;
}

constexpr bool protect_scorer(int id, int width, int height)
{
    return id < 2 && width * height >= 32 * 32;
}

constexpr int worker_cap(int width, int height, int unit_limit)
{
    return std::min(unit_limit, std::min(24, std::max(4, width * height / 96)));
}

bool safe_step(unswbc::Controller const& ct, unswbc::Direction direction)
{
    auto const* here = ct.get_tile(ct.get_position());
    if (!here || !here->get_edge(direction).is_passable() || here->get_edge(direction).is_portal()) return false;
    auto const* ahead = ct.get_tile(ct.get_position().add_dir(direction));
    return ahead && !ahead->get_dragon();
}

std::optional<unswbc::Direction> portal_step(unswbc::Controller const& ct)
{
    auto const* here = ct.get_tile(ct.get_position());
    if (!here) return std::nullopt;
    std::array const ordered{ct.get_dir(), ct.get_dir().get_left(), ct.get_dir().get_right(),
                             ct.get_dir().get_opposite()};
    for (auto direction : ordered)
        if (here->get_edge(direction).is_portal()) return direction;
    return std::nullopt;
}

bool sees_pearl(unswbc::Controller const& ct)
{
    return std::any_of(ct.get_tiles().begin(), ct.get_tiles().end(),
                       [](auto const& tile) { return tile.has_pearl(); });
}

int reachable_space(unswbc::Controller const& ct, unswbc::Direction first)
{
    auto const start = ct.get_position().add_dir(first);
    std::queue<unswbc::Position> queue;
    std::unordered_set<unswbc::Position, unswbc::PositionHash> seen{start};
    queue.push(start);

    while (!queue.empty()) {
        auto const position = queue.front();
        queue.pop();
        auto const* tile = ct.get_tile(position);
        if (!tile) continue;
        for (auto direction : unswbc::Direction::get_direction_list()) {
            if (!tile->get_edge(direction).is_passable() || tile->get_edge(direction).is_portal()) continue;
            auto const next = position.add_dir(direction);
            auto const* next_tile = ct.get_tile(next);
            if (!next_tile || next_tile->get_dragon() || !seen.insert(next).second) continue;
            queue.push(next);
        }
    }
    return static_cast<int>(seen.size());
}

std::array<unswbc::Direction, 4> directions(unswbc::Direction facing)
{
    return {facing, facing.get_left(), facing.get_right(), facing.get_opposite()};
}

unswbc::Direction choose_move(unswbc::Controller const& ct)
{
    struct Node {
        unswbc::Position position;
        unswbc::Direction first;
        int distance;
    };

    std::queue<Node> queue;
    std::unordered_set<unswbc::Position, unswbc::PositionHash> seen{ct.get_position()};
    auto const ordered = directions(ct.get_dir());
    std::array<int, 4> spaces{};
    int best_space = 0;
    for (std::size_t i = 0; i < ordered.size(); ++i) {
        if (!safe_step(ct, ordered[i])) continue;
        spaces[i] = reachable_space(ct, ordered[i]);
        if (spaces[i] > best_space) best_space = spaces[i];
    }
    for (std::size_t i = 0; i < ordered.size(); ++i) {
        auto const direction = ordered[i];
        if (spaces[i] != best_space || spaces[i] == 0) continue;
        auto next = ct.get_position().add_dir(direction);
        if (seen.insert(next).second) queue.push({next, direction, 1});
    }

    auto fallback = ct.get_dir();
    bool have_fallback = false;
    int best_countdown = std::numeric_limits<int>::max();
    int best_distance = std::numeric_limits<int>::max();

    while (!queue.empty()) {
        auto const current = queue.front();
        queue.pop();
        auto const* tile = ct.get_tile(current.position);
        if (!tile) continue;

        if (!have_fallback) {
            fallback = current.first;
            have_fallback = true;
        }
        if (tile->has_pearl()) return current.first;
        if (tile->get_pearl_time() >= 0
            && std::pair(tile->get_pearl_time(), current.distance) < std::pair(best_countdown, best_distance)) {
            best_countdown = tile->get_pearl_time();
            best_distance = current.distance;
            fallback = current.first;
        }

        for (auto direction : directions(ct.get_dir())) {
            if (!tile->get_edge(direction).is_passable() || tile->get_edge(direction).is_portal()) continue;
            auto next = current.position.add_dir(direction);
            auto const* next_tile = ct.get_tile(next);
            if (!next_tile || next_tile->get_dragon() || !seen.insert(next).second) continue;
            queue.push({next, current.first, current.distance + 1});
        }
    }

    if (have_fallback) return fallback;

    // ponytail: unknown portal exits are tried only instead of a certain collision;
    // add portal memory when portal routing becomes an experiment.
    auto const* here = ct.get_tile(ct.get_position());
    if (here) {
        for (auto direction : directions(ct.get_dir())) {
            if (here->get_edge(direction).is_passable()) return direction;
        }
    }
    return ct.get_dir();
}

} // namespace bot

#ifdef STRATEGY_SELF_TEST
int main()
{
    static_assert(bot::better({true, 2, 2}, {false, 99, 99}));
    static_assert(bot::better({true, 5, 5}, {true, 4, 100}));
    static_assert(bot::better({true, 5, 9}, {true, 5, 8}));
    static_assert(bot::can_sprint(3, 2) && !bot::can_sprint(3, 3));
    static_assert(bot::can_split(6, 2, 1, 64));
    static_assert(!bot::can_split(3, 2, 1, 64));
    static_assert(!bot::can_split(6, 2, 64, 64));
    static_assert(bot::protect_scorer(0, 32, 32));
    static_assert(!bot::protect_scorer(2, 32, 32));
    static_assert(!bot::protect_scorer(0, 16, 16));
    static_assert(bot::worker_cap(11, 11, 64) == 4);
    static_assert(bot::worker_cap(64, 64, 64) == 24);

    unswbc::Game game(10, 10, 64);
    unswbc::game = &game;
    unswbc::Tile here({5, 5});
    here.dragon_part = unswbc::DragonPart({5, 5}, 0, unswbc::Team::A, unswbc::Direction::NORTH, true);
    unswbc::Tile north({5, 4});
    unswbc::Vision vision({here, north});
    unswbc::Controller controller(0, unswbc::Team::A, unswbc::Direction::NORTH, vision, 64);
    controller.head.position = {5, 5};
    assert(bot::safe_step(controller, unswbc::Direction::NORTH));
    assert(bot::reachable_space(controller, unswbc::Direction::NORTH) == 1);
    controller.vision.get_tile({5, 5})->get_edge(unswbc::Direction::NORTH).edge_type = unswbc::EdgeType::KELP;
    assert(!bot::safe_step(controller, unswbc::Direction::NORTH));
}
#else
int main()
{
    auto [ct, game] = unswbc::init();
    while (unswbc::update(ct, game)) {
        auto const [width, height] = game.get_map_size();
        bool const scorer = bot::protect_scorer(ct.get_id(), width, height);
        int const cap = bot::worker_cap(width, height, game.get_unit_limit());
        auto const portal = bot::portal_step(ct);
        auto const ordered = bot::directions(ct.get_dir());
        bool const safe = std::any_of(ordered.begin(), ordered.end(),
                                      [&ct](auto direction) { return bot::safe_step(ct, direction); });
        int const largest_child = ct.get_length() - 2;

        if (!safe && !portal && bot::can_split(ct.get_length(), largest_child, ct.get_unit_count(), game.get_unit_limit())) {
            ct.do_split(largest_child);
#ifdef BOT_DEBUG
            ct.set_indicator_string("escape-split=" + std::to_string(largest_child));
#endif
        } else if (!scorer && ct.get_unit_count() < cap && ct.can_split(2)) {
            ct.do_split(2);
#ifdef BOT_DEBUG
            ct.set_indicator_string("split=2");
#endif
        } else if (!scorer && ct.get_length() <= 3 && ct.get_id() % 4 == 3
                   && !bot::sees_pearl(ct) && portal) {
            ct.make_move(*portal);
#ifdef BOT_DEBUG
            ct.set_indicator_string("portal-explore");
#endif
        } else {
            auto const move = bot::choose_move(ct);
            ct.make_move(move);
#ifdef BOT_DEBUG
            auto const space = bot::safe_step(ct, move) ? bot::reachable_space(ct, move) : 0;
            ct.set_indicator_string("space=" + std::to_string(space) + " move=" + static_cast<char>(move.value));
#endif
        }
        unswbc::end_turn();
    }
}
#endif
