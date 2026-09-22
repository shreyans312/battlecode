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

enum class MapKind { UNKNOWN, ARENA, SCHOOLTIME };

constexpr MapKind map_kind(int width, int height)
{
    if (width == 11 && height == 11) return MapKind::ARENA;
    if (width == 60 && height == 40) return MapKind::SCHOOLTIME;
    return MapKind::UNKNOWN;
}

int wrapped_distance(unswbc::Position a, unswbc::Position b, unswbc::Game const& game)
{
    int const dx = std::abs(a.x - b.x);
    int const dy = std::abs(a.y - b.y);
    return std::min(dx, game.width - dx) + std::min(dy, game.height - dy);
}

struct Route {
    MapKind map = MapKind::UNKNOWN;
    int waypoint = 0;
};

std::optional<unswbc::Position> strategic_target(Route& route, unswbc::Controller const& ct,
                                                  unswbc::Game const& game)
{
    auto const position = ct.get_position();
    bool const team_a = ct.get_team() == unswbc::Team::A;
    auto advance = [&](auto const& points) {
        if (wrapped_distance(position, points[route.waypoint % points.size()], game) <= 1) ++route.waypoint;
        return points[route.waypoint % points.size()];
    };

    switch (route.map) {
    case MapKind::ARENA: {
        static const std::array points{unswbc::Position{2, 2}, unswbc::Position{8, 2},
                                       unswbc::Position{8, 8}, unswbc::Position{2, 8}};
        if (route.waypoint == 0) route.waypoint = team_a ? 0 : 2;
        return advance(points);
    }
    case MapKind::SCHOOLTIME: {
        static const std::array a{unswbc::Position{9, 18}, unswbc::Position{15, 10},
                                  unswbc::Position{29, 36}};
        static const std::array b{unswbc::Position{50, 18}, unswbc::Position{44, 10},
                                  unswbc::Position{30, 36}};
        int const role = std::min(2, ct.get_id() / 2);
        return team_a ? a[role] : b[role];
    }
    case MapKind::UNKNOWN: return std::nullopt;
    }
    return std::nullopt;
}

bool strategic_split(unswbc::Controller const& ct, unswbc::Game const& game)
{
    auto const [width, height] = game.get_map_size();
    return !protect_scorer(ct.get_id(), width, height)
           && ct.get_unit_count() < worker_cap(width, height, game.get_unit_limit()) && ct.can_split(2);
}

bool safe_step(unswbc::Controller const& ct, unswbc::Direction direction)
{
    auto const* here = ct.get_tile(ct.get_position());
    if (!here || !here->get_edge(direction).is_passable() || here->get_edge(direction).is_portal()) return false;
    auto const* ahead = ct.get_tile(ct.get_position().add_dir(direction));
    return ahead && !ahead->get_dragon();
}

int safe_exits(unswbc::Controller const& ct, unswbc::Position position,
               unswbc::Direction facing)
{
    auto const* tile = ct.get_tile(position);
    if (!tile) return 0;
    int exits = 0;
    for (auto direction : unswbc::Direction::get_direction_list()) {
        if (direction == facing.get_opposite() || !tile->get_edge(direction).is_passable()
            || tile->get_edge(direction).is_portal()) continue;
        auto const* next = ct.get_tile(position.add_dir(direction));
        exits += next && !next->get_dragon();
    }
    return exits;
}

bool traffic_safe_step(unswbc::Controller const& ct, unswbc::Direction direction)
{
    if (!safe_step(ct, direction)) return false;
    auto const next = ct.get_position().add_dir(direction);
    if (safe_exits(ct, next, direction) > 1) return true;

    for (auto const& tile : ct.get_tiles()) {
        auto const* dragon = tile.get_dragon();
        if (!dragon || !dragon->is_head() || dragon->get_team() != ct.get_team()
            || dragon->get_id() >= ct.get_id() || dragon->get_dir() != direction.get_opposite()) continue;
        bool const aligned = tile.get_position().x == next.x || tile.get_position().y == next.y;
        if (aligned && wrapped_distance(tile.get_position(), next, *unswbc::game) <= 3) return false;
    }
    return true;
}

int movement_cost(unswbc::Controller const& ct, unswbc::Direction direction,
                  std::optional<unswbc::Position> target)
{
    auto const next = ct.get_position().add_dir(direction);
    int const exits = safe_exits(ct, next, direction);
    int cost = target ? wrapped_distance(next, *target, *unswbc::game) : 0;
    cost += 16 * std::max(0, 2 - exits) - 4 * exits;

    for (auto const& tile : ct.get_tiles()) {
        auto const* dragon = tile.get_dragon();
        if (!dragon || !dragon->is_head() || dragon->get_team() != ct.get_team()
            || dragon->get_id() == ct.get_id()) continue;
        int const proximity = std::max(0, 4 - wrapped_distance(next, tile.get_position(), *unswbc::game));
        cost += proximity * (dragon->get_id() < ct.get_id() ? 8 : 3);
    }
    return cost;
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

unswbc::Direction choose_move(unswbc::Controller const& ct,
                              std::optional<unswbc::Position> target = std::nullopt)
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
    std::optional<unswbc::Direction> target_first;
    int target_distance = std::numeric_limits<int>::max();
    for (std::size_t i = 0; i < ordered.size(); ++i) {
        auto const direction = ordered[i];
        if (spaces[i] != best_space || spaces[i] == 0) continue;
        auto next = ct.get_position().add_dir(direction);
        if (target) {
            int const distance = wrapped_distance(next, *target, *unswbc::game);
            if (distance < target_distance) {
                target_distance = distance;
                target_first = direction;
            }
        }
        if (seen.insert(next).second) queue.push({next, direction, 1});
    }

    auto fallback = target_first.value_or(ct.get_dir());
    bool have_fallback = target_first.has_value();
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
    static_assert(bot::map_kind(11, 11) == bot::MapKind::ARENA);
    static_assert(bot::map_kind(16, 16) == bot::MapKind::UNKNOWN);
    static_assert(bot::map_kind(60, 40) == bot::MapKind::SCHOOLTIME);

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
    auto const [width, height] = game.get_map_size();
    bot::Route route;
    bool first_turn = true;
    while (unswbc::update(ct, game)) {
        if (first_turn) {
            route.map = bot::map_kind(width, height);
            first_turn = false;
        }
        auto const target = bot::strategic_target(route, ct, game);
        bool const use_traffic = width != 25 || height != 25;
        auto const portal = use_traffic ? std::nullopt : bot::portal_step(ct);
        auto const ordered = bot::directions(ct.get_dir());
        bool const safe = std::any_of(ordered.begin(), ordered.end(),
            [&](auto direction) {
                return use_traffic ? bot::traffic_safe_step(ct, direction) : bot::safe_step(ct, direction);
            });
        int const largest_child = ct.get_length() - 2;

        if (!safe && !portal
            && bot::can_split(ct.get_length(), largest_child, ct.get_unit_count(), game.get_unit_limit())) {
            ct.do_split(largest_child);
#ifdef BOT_DEBUG
            ct.set_indicator_string("escape-split=" + std::to_string(largest_child));
#endif
        } else if (bot::strategic_split(ct, game)) {
            ct.do_split(2);
#ifdef BOT_DEBUG
            ct.set_indicator_string("split=2");
#endif
        } else if (!use_traffic && !bot::protect_scorer(ct.get_id(), width, height)
                   && ct.get_length() <= 3 && ct.get_id() % 4 == 3
                   && !bot::sees_pearl(ct) && portal) {
            ct.make_move(*portal);
        } else {
            auto move = bot::choose_move(ct, target);
            if (use_traffic && !bot::traffic_safe_step(ct, move)) {
                int best_cost = std::numeric_limits<int>::max();
                for (auto direction : ordered) {
                    if (!bot::traffic_safe_step(ct, direction)) continue;
                    int const cost = bot::movement_cost(ct, direction, target);
                    if (cost < best_cost) {
                        best_cost = cost;
                        move = direction;
                    }
                }
            }
            ct.make_move(move);
#ifdef BOT_DEBUG
            auto const space = bot::safe_step(ct, move) ? bot::reachable_space(ct, move) : 0;
            ct.set_indicator_string("map=" + std::to_string(static_cast<int>(route.map))
                                    + " space=" + std::to_string(space)
                                    + " move=" + static_cast<char>(move.value));
#endif
        }
        unswbc::end_turn();
    }
}
#endif
