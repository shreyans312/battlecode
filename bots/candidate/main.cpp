#include "helper.hpp"

#include <array>
#include <cassert>
#include <limits>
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

bool safe_step(unswbc::Controller const& ct, unswbc::Direction direction)
{
    auto const* here = ct.get_tile(ct.get_position());
    if (!here || !here->get_edge(direction).is_passable() || here->get_edge(direction).is_portal()) return false;
    auto const* ahead = ct.get_tile(ct.get_position().add_dir(direction));
    return ahead && !ahead->get_dragon();
}

std::optional<std::vector<unswbc::Direction>> worker_attack(unswbc::Controller const& ct)
{
    if (ct.get_length() > 3 || ct.get_unit_count() <= 1) return std::nullopt;
    auto const* here = ct.get_tile(ct.get_position());
    if (!here) return std::nullopt;
    auto worthwhile = [&](unswbc::Position position) {
        auto const* tile = ct.get_tile(position);
        auto const* enemy = tile ? tile->get_dragon() : nullptr;
        if (!enemy || !enemy->is_head() || enemy->get_team() == ct.get_team()) return false;
        int visible_length = 0;
        for (auto const& seen : ct.get_tiles()) {
            auto const* part = seen.get_dragon();
            if (part && part->get_id() == enemy->get_id()) ++visible_length;
        }
        return visible_length >= ct.get_length();
    };
    for (auto direction : unswbc::Direction::get_direction_list()) {
        auto const& edge = here->get_edge(direction);
        if (!edge.is_passable() || edge.is_portal()) continue;
        if (worthwhile(ct.get_position().add_dir(direction))) return std::vector{direction};
    }
    if (!can_sprint(ct.get_length(), 2)) return std::nullopt;
    for (auto first : unswbc::Direction::get_direction_list()) {
        if (!safe_step(ct, first)) continue;
        auto const position = ct.get_position().add_dir(first);
        auto const* tile = ct.get_tile(position);
        for (auto second : unswbc::Direction::get_direction_list()) {
            auto const& edge = tile->get_edge(second);
            if (!edge.is_passable() || edge.is_portal()) continue;
            if (worthwhile(position.add_dir(second))) return std::vector{first, second};
        }
    }
    return std::nullopt;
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
    controller.length = 2;
    controller.unit_count = 2;
    controller.vision = unswbc::Vision({here,
        unswbc::Tile({5, 4}, unswbc::DragonPart({5, 4}, 1, unswbc::Team::B, unswbc::Direction::NORTH, true)),
        unswbc::Tile({5, 3}, unswbc::DragonPart({5, 3}, 1, unswbc::Team::B, unswbc::Direction::NORTH, false))});
    assert(bot::worker_attack(controller).has_value());
    controller.unit_count = 1;
    assert(!bot::worker_attack(controller));
    controller.unit_count = 2;
    controller.vision.get_tile({5, 4})->dragon_part->team = unswbc::Team::A;
    assert(!bot::worker_attack(controller));
    controller.length = 3;
    controller.vision = unswbc::Vision({here, north,
        unswbc::Tile({5, 3}, unswbc::DragonPart({5, 3}, 1, unswbc::Team::B, unswbc::Direction::EAST, true)),
        unswbc::Tile({4, 3}, unswbc::DragonPart({4, 3}, 1, unswbc::Team::B, unswbc::Direction::EAST, false)),
        unswbc::Tile({3, 3}, unswbc::DragonPart({3, 3}, 1, unswbc::Team::B, unswbc::Direction::EAST, false))});
    assert(bot::worker_attack(controller)->size() == 2);
    controller.length = 2;
    assert(!bot::worker_attack(controller));
    controller.length = 3;
    controller.vision.get_tile({5, 4})->get_edge(unswbc::Direction::NORTH).edge_type = unswbc::EdgeType::PORTAL;
    assert(!bot::worker_attack(controller));
}
#else
int main()
{
    auto [ct, game] = unswbc::init();
    while (unswbc::update(ct, game)) {
        auto const [width, height] = game.get_map_size();
        bool const scorer = bot::protect_scorer(ct.get_id(), width, height);
        auto const attack = scorer ? std::nullopt : bot::worker_attack(ct);
        if (attack) {
            ct.make_moves(*attack);
#ifdef BOT_DEBUG
            ct.set_indicator_string("worker head trade");
#endif
        } else if (!scorer && ct.can_split(2)) {
            ct.do_split(2);
#ifdef BOT_DEBUG
            ct.set_indicator_string("split=2");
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
