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

#ifdef DISABLE_ACTIVE_PORTALS
constexpr int scout_length = 3, scout_cooldown = 32;
constexpr unsigned scout_chance = 5, stalled_chance = 25;
#else
constexpr int scout_length = 5, scout_cooldown = 12;
constexpr unsigned scout_chance = 15, stalled_chance = 50;
#endif

constexpr bool split_policy(bool scorer, int length, int units, int round, int last_split, bool grower)
{
#ifdef DISABLE_HEDGED_SPLIT
    return !scorer && length >= 4;
#else
    if (round - last_split < 4) return false;
    if (scorer) return units <= 2 && round < 250 && length >= 8;
    return length >= (grower ? 6 : 4); // Only a minority retains four segments.
#endif
}

bool body_clear_of_portals(unswbc::Controller const& ct)
{
    int visible = 0;
    for (auto const& tile : ct.get_tiles()) {
        auto const* part = tile.get_dragon();
        if (!part || part->get_id() != ct.get_id()) continue;
        ++visible;
        if (part->is_head()) continue;
        auto const direction = part->get_dir();
        auto const& edge = tile.get_edge(direction);
        if (!edge.is_passable() || edge.is_portal()) return false;
        auto const* next = ct.get_tile(tile.position.add_dir(direction));
        auto const* front = next ? next->get_dragon() : nullptr;
        if (!front || front->get_id() != ct.get_id()) return false;
    }
    return visible == ct.get_length();
}

// Reproducible pseudorandom risk: no clock, entropy source or shared memory.
std::uint32_t portal_roll(int id, int round)
{
    std::uint32_t x = std::uint32_t(id) * 0x9e3779b9u ^ std::uint32_t(round) * 0x85ebca6bu;
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x % 100;
}

struct PortalScout {
    int previous_length = -1;
    int last_growth = 0;
    int last_crossing = -1000;
    bool split_after_crossing = false;
    std::unordered_set<int> explored;

    void observe(unswbc::Controller const& ct, int round)
    {
        if (previous_length < 0 || ct.get_length() > previous_length) last_growth = round;
        previous_length = ct.get_length();
    }

    std::optional<unswbc::Direction> choose(unswbc::Controller const& ct, unswbc::Game const& game,
        unsigned roll)
    {
        auto const [width, height] = game.get_map_size();
        int const round = game.get_round_num();
        if (protect_scorer(ct.get_id(), width, height) || ct.get_length() > scout_length
            || ct.get_unit_count() < 3 || round - last_crossing < scout_cooldown)
            return std::nullopt;
        if (roll >= (round - last_growth >= 12 ? stalled_chance : scout_chance)) return std::nullopt;
        auto const* here = ct.get_tile(ct.get_position());
        if (!here) return std::nullopt;
        for (auto direction : unswbc::Direction::get_direction_list()) {
            auto const& edge = here->get_edge(direction);
            int const id = edge.get_portal_id();
            if (!edge.is_portal() || id < 0 || explored.contains(id)) continue;
            bool occupied_exit = false;
            // Matching direction represents each physical edge only once.
            for (auto const& tile : ct.get_tiles()) {
                if (tile.position == ct.get_position()) continue;
                auto const& other = tile.get_edge(direction);
                if (!other.is_portal() || other.get_portal_id() != id) continue;
                auto const* exit = ct.get_tile(tile.position.add_dir(direction));
                if (exit && exit->get_dragon()) occupied_exit = true;
            }
            if (occupied_exit) continue;
            // ponytail: an unseen exit is an explicit scout risk, not a safe route.
            // One try per portal ID; add reusable portal routing after evidence.
            explored.insert(id);
            last_crossing = round;
            split_after_crossing = false;
            return direction;
        }
        return std::nullopt;
    }
};

struct Exploration {
    std::array<int, 64 * 64> last_visit{};
    int until = 0;

    bool update(unswbc::Controller const& ct, int round, bool stalled_worker)
    {
        auto p = ct.get_position();
        int& last = last_visit[p.y * 64 + p.x];
        if (!stalled_worker) until = 0;
        else if (last > 0 && round - last <= 12) until = round + 6;
        last = round;
        return stalled_worker && round <= until;
    }
};

bool safe_step(unswbc::Controller const& ct, unswbc::Direction direction)
{
    auto const* here = ct.get_tile(ct.get_position());
    if (!here || !here->get_edge(direction).is_passable() || here->get_edge(direction).is_portal()) return false;
    auto const* ahead = ct.get_tile(ct.get_position().add_dir(direction));
    return ahead && !ahead->get_dragon();
}

bool emergency_split(unswbc::Controller const& ct)
{
    if (!ct.can_split(2)) return false;
    for (auto direction : unswbc::Direction::get_direction_list()) {
        if (safe_step(ct, direction)) return false;
    }
    return true;
}

std::optional<unswbc::Direction> worker_attack(unswbc::Controller const& ct)
{
    if (ct.get_length() > 3 || ct.get_unit_count() <= 1) return std::nullopt;
    auto const* here = ct.get_tile(ct.get_position());
    if (!here) return std::nullopt;
    for (auto direction : unswbc::Direction::get_direction_list()) {
        auto const& edge = here->get_edge(direction);
        if (!edge.is_passable() || edge.is_portal()) continue;
        auto const* tile = ct.get_tile(ct.get_position().add_dir(direction));
        auto const* enemy = tile ? tile->get_dragon() : nullptr;
        if (!enemy || !enemy->is_head() || enemy->get_team() == ct.get_team()) continue;
        int visible_length = 0;
        for (auto const& seen : ct.get_tiles()) {
            auto const* part = seen.get_dragon();
            if (part && part->get_id() == enemy->get_id()) ++visible_length;
        }
        if (visible_length >= ct.get_length()) return direction;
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

unswbc::Direction choose_move(unswbc::Controller const& ct,
    std::array<int, 64 * 64> const* last_visit = nullptr)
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
    int oldest_visit = std::numeric_limits<int>::max();
    int explore_distance = 0;
    std::optional<unswbc::Direction> explore_move;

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
        if (last_visit) {
            int const visited = (*last_visit)[current.position.y * 64 + current.position.x];
            if (std::pair(visited, -current.distance) < std::pair(oldest_visit, -explore_distance)) {
                oldest_visit = visited;
                explore_distance = current.distance;
                explore_move = current.first;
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

    if (explore_move) return *explore_move;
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

    bot::PortalScout scout;
    controller.vision = unswbc::Vision({here, north});
    controller.vision.get_tile({5, 5})->get_edge(unswbc::Direction::NORTH) =
        unswbc::Edge(true, unswbc::EdgeType::PORTAL, 7);
    controller.unit_count = 3;
    game.round_num = 1;
    scout.observe(controller, game.round_num);
    assert(!scout.choose(controller, game, bot::scout_chance));
    int risk5 = 0, risk25 = 0;
    for (int seed = 0; seed < 10000; ++seed) {
        auto roll = bot::portal_roll(seed, 100);
        assert(roll < 100 && roll == bot::portal_roll(seed, 100));
        risk5 += roll < 5;
        risk25 += roll < 25;
    }
    assert(risk5 > 400 && risk5 < 600 && risk25 > 2300 && risk25 < 2700);
    game.round_num = 13;
    controller.unit_count = 1;
    assert(!scout.choose(controller, game, 0));
    controller.unit_count = 3;
    controller.length = bot::scout_length + 1;
    assert(!scout.choose(controller, game, 0));
    controller.length = 2;
    assert(!scout.choose(controller, game, bot::stalled_chance));
    assert(scout.choose(controller, game, bot::stalled_chance - 1) == unswbc::Direction::NORTH);
    game.round_num = 45;
    assert(!scout.choose(controller, game, 0)); // Do not loop through the same portal.
    scout.explored.clear();
    controller.length = 3;
    scout.observe(controller, game.round_num);
    assert(!scout.choose(controller, game, bot::scout_chance)); // Growth restores the lower risk rate.
    game.round_num = 57;
    auto partner = unswbc::Tile({1, 1});
    partner.get_edge(unswbc::Direction::NORTH) = unswbc::Edge(true, unswbc::EdgeType::PORTAL, 7);
    controller.vision = unswbc::Vision({*controller.vision.get_tile({5, 5}), north, partner,
        unswbc::Tile({1, 0}, unswbc::DragonPart({1, 0}, 1, unswbc::Team::B, unswbc::Direction::NORTH, true))});
    assert(!scout.choose(controller, game, 0));
    controller.vision.get_tile({1, 0})->dragon_part.reset();
    assert(scout.choose(controller, game, 0) == unswbc::Direction::NORTH);
    scout.explored.clear();
    assert(!scout.choose(controller, game, 0)); // Cooldown also limits different portals.
    game.width = game.height = 32;
    game.round_num = 100;
    assert(!scout.choose(controller, game, 0)); // Initial scorer is protected.
    controller.vision = unswbc::Vision({here, north, unswbc::Tile({6, 5})});
    bot::Exploration exploration;
    assert(!exploration.update(controller, 1, true));
    assert(exploration.update(controller, 9, true));
    assert(!exploration.update(controller, 10, false));
    assert(bot::choose_move(controller) == unswbc::Direction::NORTH);
    exploration.last_visit[4 * 64 + 5] = 8;
    assert(bot::choose_move(controller, &exploration.last_visit) == unswbc::Direction::EAST);
    controller.vision.get_tile({5, 4})->pearl = true;
    assert(bot::choose_move(controller, &exploration.last_visit) == unswbc::Direction::NORTH);
#ifndef DISABLE_HEDGED_SPLIT
    static_assert(!bot::split_policy(false, 4, 4, 100, 0, true));
    static_assert(bot::split_policy(false, 6, 4, 100, 0, true));
    static_assert(bot::split_policy(false, 4, 4, 100, 0, false));
    static_assert(!bot::split_policy(false, 12, 4, 100, 98, false));
    static_assert(bot::split_policy(true, 8, 2, 100, 0, false));
    static_assert(!bot::split_policy(true, 30, 5, 100, 0, false));
    static_assert(!bot::split_policy(true, 30, 2, 400, 0, false));
#endif
    controller.length = 2;
    auto tail = unswbc::Tile({5, 6}, unswbc::DragonPart({5, 6}, 0, unswbc::Team::A,
        unswbc::Direction::NORTH, false));
    controller.vision = unswbc::Vision({here, tail});
    assert(bot::body_clear_of_portals(controller));
    controller.vision.get_tile({5, 6})->get_edge(unswbc::Direction::NORTH) =
        unswbc::Edge(true, unswbc::EdgeType::PORTAL, 9);
    assert(!bot::body_clear_of_portals(controller));
    controller.vision = unswbc::Vision({here});
    assert(!bot::body_clear_of_portals(controller));
    controller.length = 4;
    assert(bot::emergency_split(controller));
    controller.vision = unswbc::Vision({here, north});
    assert(!bot::emergency_split(controller));
}
#else
int main()
{
    auto [ct, game] = unswbc::init();
    bot::PortalScout scout;
    bot::Exploration exploration;
    int last_split = -1000;
    while (unswbc::update(ct, game)) {
        scout.observe(ct, game.get_round_num());
        auto const [width, height] = game.get_map_size();
        bool const scorer = bot::protect_scorer(ct.get_id(), width, height);
        bool const explore = exploration.update(ct, game.get_round_num(),
            !scorer && game.get_round_num() - scout.last_growth >= 12);
        auto const attack = scorer ? std::nullopt : bot::worker_attack(ct);
        bool split = ct.can_split(2) && bot::split_policy(scorer, ct.get_length(), ct.get_unit_count(),
            game.get_round_num(), last_split, ct.get_id() >= 4 && ct.get_unit_count() >= 4
                && bot::portal_roll(ct.get_id(), 0) < 25);
        bool const emergency = bot::emergency_split(ct);
        bool post_portal = false;
#ifndef DISABLE_ACTIVE_PORTALS
        bool const recent_portal = !scout.split_after_crossing
            && game.get_round_num() > scout.last_crossing && game.get_round_num() - scout.last_crossing <= 16;
        if (recent_portal) {
            bool const clear = bot::body_clear_of_portals(ct);
            if (!clear) split = false; // Do not leave a child behind at the entrance.
            else post_portal = !scorer && ct.can_split(2) && game.get_round_num() - last_split >= 8;
        }
        auto const portal = (!attack && !post_portal && !emergency)
            ? scout.choose(ct, game, bot::portal_roll(ct.get_id(), game.get_round_num())) : std::nullopt;
#else
        auto const portal = (!attack && !split && !emergency)
            ? scout.choose(ct, game, bot::portal_roll(ct.get_id(), game.get_round_num())) : std::nullopt;
#endif
        if (attack) {
            ct.make_move(*attack);
#ifdef BOT_DEBUG
            ct.set_indicator_string("worker head trade");
#endif
        } else if (portal) {
            ct.make_move(*portal);
#ifdef BOT_DEBUG
            ct.set_indicator_string("portal scout");
#endif
        } else if (split || post_portal || emergency) {
            ct.do_split(2);
            last_split = game.get_round_num();
            scout.split_after_crossing = true;
#ifdef BOT_DEBUG
            ct.set_indicator_string(emergency ? "emergency split=2"
                : post_portal ? "post-portal split=2" : "hedged split=2");
#endif
        } else {
            auto const move = bot::choose_move(ct, explore ? &exploration.last_visit : nullptr);
#ifndef DISABLE_ACTIVE_PORTALS
            if (ct.get_tile(ct.get_position())->get_edge(move).is_portal()) {
                scout.last_crossing = game.get_round_num();
                scout.split_after_crossing = false;
            }
#endif
            ct.make_move(move);
#ifdef BOT_DEBUG
            auto const space = bot::safe_step(ct, move) ? bot::reachable_space(ct, move) : 0;
            ct.set_indicator_string("space=" + std::to_string(space) + " move=" + static_cast<char>(move.value)
                + (explore ? " explore" : ""));
#endif
        }
        unswbc::end_turn();
    }
}
#endif
