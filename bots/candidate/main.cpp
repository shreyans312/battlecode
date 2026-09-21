#include "helper.hpp"

#include <array>
#include <cassert>
#include <limits>
#include <queue>
#include <unordered_set>
#include <algorithm>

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

constexpr int space_floor(int best, int length, bool adventurous)
{
    return adventurous ? std::min(best, length + 2) : best;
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
#ifndef DISABLE_SPRINT_ATTACK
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
#endif
    return std::nullopt;
}

int distance(unswbc::Position a, unswbc::Position b, unswbc::Game const& game)
{
    auto const [width, height] = game.get_map_size();
    int const dx = std::abs(a.x - b.x), dy = std::abs(a.y - b.y);
    return std::min(dx, width - dx) + std::min(dy, height - dy);
}

// One pearl report: 4-bit team marker, 7-bit sender, 9-bit round, 6-bit y/x.
// This is a routing hint, not authentication. Never relay or trust it for safety.
std::uint32_t pearl_message(unswbc::Position p, int round, int id, unswbc::Team team)
{
    return (std::uint32_t(team == unswbc::Team::A ? 10 : 11) << 28)
        | (std::uint32_t(id & 127) << 21) | (std::uint32_t(round & 511) << 12)
        | (std::uint32_t(p.y) << 6) | std::uint32_t(p.x);
}

struct PearlHint {
    std::optional<unswbc::Position> target;
    int expires = -1;

    void receive(unswbc::Controller const& ct, unswbc::Game const& game)
    {
        int const round = game.get_round_num();
        if (round > expires) target.reset();
        if (target) {
            auto const* visible = ct.get_tile(*target);
            if (visible && !visible->has_pearl()) target.reset();
        }
        for (auto message : ct.get_sonar_messages()) {
            if ((message >> 28) != (ct.get_team() == unswbc::Team::A ? 10u : 11u)) continue;
            if (((message >> 21) & 127) == unsigned(ct.get_id() & 127)) continue;
            int const age = (round - int((message >> 12) & 511) + 512) % 512;
            unswbc::Position p{int(message & 63), int((message >> 6) & 63)};
            auto const* visible = ct.get_tile(p);
            if (age > 8 || !p.is_in_map() || (visible && !visible->has_pearl())) continue;
            if (!target || distance(ct.get_position(), p, game) < distance(ct.get_position(), *target, game)) {
                target = p;
                expires = round - age + 8;
            }
        }
    }
};

void report_pearl(unswbc::Controller& ct, unswbc::Game const& game)
{
    if ((game.get_round_num() + ct.get_id()) % 4 != 0) return;
    std::optional<unswbc::Position> target;
    for (auto const& tile : ct.get_tiles()) {
        if (tile.has_pearl() && (!target || distance(ct.get_position(), tile.position, game)
            < distance(ct.get_position(), *target, game))) target = tile.position;
    }
    if (target) ct.send_sonar(pearl_message(*target, game.get_round_num(), ct.get_id(), ct.get_team()));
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

unswbc::Direction choose_move(unswbc::Controller const& ct, std::optional<unswbc::Position> hint = std::nullopt,
    bool adventurous = false)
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
    int const required_space = space_floor(best_space, ct.get_length(), adventurous);
    for (std::size_t i = 0; i < ordered.size(); ++i) {
        auto const direction = ordered[i];
        if (spaces[i] < required_space || spaces[i] == 0) continue;
        auto next = ct.get_position().add_dir(direction);
        if (seen.insert(next).second) queue.push({next, direction, 1});
    }

    auto fallback = ct.get_dir();
    bool have_fallback = false;
    int best_countdown = std::numeric_limits<int>::max();
    int best_distance = std::numeric_limits<int>::max();
    int hint_distance = hint ? distance(ct.get_position(), *hint, *unswbc::game) : 0;
    std::optional<unswbc::Direction> hint_move;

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
        if (hint) {
            int const remaining = distance(current.position, *hint, *unswbc::game);
            if (remaining < hint_distance) {
                hint_distance = remaining;
                hint_move = current.first;
            }
        }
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

    if (hint_move) return *hint_move;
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
    static_assert(bot::space_floor(40, 3, true) == 5);
    static_assert(bot::space_floor(40, 3, false) == 40);
    static_assert(bot::space_floor(2, 3, true) == 2);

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
#ifndef DISABLE_SPRINT_ATTACK
    assert(bot::worker_attack(controller)->size() == 2);
#else
    assert(!bot::worker_attack(controller));
#endif
    controller.length = 2;
    assert(!bot::worker_attack(controller));
    controller.length = 3;
    controller.vision.get_tile({5, 4})->get_edge(unswbc::Direction::NORTH).edge_type = unswbc::EdgeType::PORTAL;
    assert(!bot::worker_attack(controller));

    assert(bot::distance({0, 0}, {9, 9}, game) == 2);
    game.round_num = 100;
    bot::PearlHint hint;
    auto message = bot::pearl_message({9, 9}, 100, 2, unswbc::Team::A);
    controller.sonar_messages = {message};
    hint.receive(controller, game);
    assert(hint.target == unswbc::Position(9, 9) && hint.expires == 108);
    game.round_num = 101;
    hint.receive(controller, game);
    assert(hint.expires == 108); // Duplicates do not renew a stale observation.
    game.round_num = 109;
    hint.receive(controller, game);
    assert(!hint.target);
    game.round_num = 100;
    controller.sonar_messages = {
        bot::pearl_message({9, 9}, 100, 2, unswbc::Team::B),
        bot::pearl_message({9, 9}, 100, 0, unswbc::Team::A),
        bot::pearl_message({9, 9}, 101, 2, unswbc::Team::A),
        bot::pearl_message({12, 9}, 100, 2, unswbc::Team::A),
        bot::pearl_message({5, 4}, 100, 2, unswbc::Team::A)};
    hint.receive(controller, game);
    assert(!hint.target); // Wrong team/self/future/outside-map/locally disproven.
    controller.sonar_messages = {message};
    hint.receive(controller, game);
    controller.vision = unswbc::Vision({here, north, unswbc::Tile({9, 9})});
    controller.sonar_messages.clear();
    hint.receive(controller, game);
    assert(!hint.target);
}
#else
int main()
{
    auto [ct, game] = unswbc::init();
    bot::PearlHint hint;
    while (unswbc::update(ct, game)) {
#ifndef DISABLE_PEARL_SONAR
        hint.receive(ct, game);
#endif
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
            bool const adventurous = !scorer && ct.get_length() <= 3 && ct.get_unit_count() > 1;
            auto const move = bot::choose_move(ct, hint.target, adventurous);
            ct.make_move(move);
#ifdef BOT_DEBUG
            auto const space = bot::safe_step(ct, move) ? bot::reachable_space(ct, move) : 0;
            ct.set_indicator_string("space=" + std::to_string(space) + " move=" + static_cast<char>(move.value)
                + (hint.target ? " sonar=" + std::to_string(hint.target->x) + "," + std::to_string(hint.target->y) : ""));
#endif
        }
#ifndef DISABLE_PEARL_SONAR
        bot::report_pearl(ct, game);
#endif
        unswbc::end_turn();
    }
}
#endif
