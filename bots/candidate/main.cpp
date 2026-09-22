#include "helper.hpp"

#include <algorithm>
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

// A two-round local claim. It may be intercepted or forged, so it only breaks
// ties between currently visible pearls and never overrides movement safety.
std::uint32_t claim_message(unswbc::Position p, int round, int id, unswbc::Team team)
{
    return (std::uint32_t(team == unswbc::Team::A ? 12 : 13) << 28)
        | (std::uint32_t(id & 127) << 21) | (std::uint32_t(round & 511) << 12)
        | (std::uint32_t(p.y) << 6) | std::uint32_t(p.x);
}

struct PearlClaim {
    std::optional<unswbc::Position> target;
    int expires = -1;

    void receive(unswbc::Controller const& ct, unswbc::Game const& game)
    {
        int const round = game.get_round_num();
        if (round > expires) target.reset();
        for (auto message : ct.get_sonar_messages()) {
            if ((message >> 28) != (ct.get_team() == unswbc::Team::A ? 12u : 13u)) continue;
            if (((message >> 21) & 127) == unsigned(ct.get_id() & 127)) continue;
            int const age = (round - int((message >> 12) & 511) + 512) % 512;
            unswbc::Position p{int(message & 63), int((message >> 6) & 63)};
            auto const* visible = ct.get_tile(p);
            if (age > 2 || !p.is_in_map() || (visible && !visible->has_pearl())) continue;
            target = p;
            expires = round - age + 2;
        }
        if (target) {
            auto const* visible = ct.get_tile(*target);
            if (visible && !visible->has_pearl()) target.reset();
        }
    }
};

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
        if (protect_scorer(ct.get_id(), width, height) || ct.get_length() > 3
            || ct.get_unit_count() < 3 || round - last_crossing < 32)
            return std::nullopt;
        if (roll >= (round - last_growth >= 12 ? 25u : 5u)) return std::nullopt;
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

int grid_distance(unswbc::Position a, unswbc::Position b)
{
    auto const [width, height] = unswbc::game->get_map_size();
    int const dx = std::abs(a.x - b.x);
    int const dy = std::abs(a.y - b.y);
    return std::min(dx, width - dx) + std::min(dy, height - dy);
}

bool vision_edge(unswbc::Position centre, unswbc::Position p)
{
    auto const [width, height] = unswbc::game->get_map_size();
    int const dx = std::abs(centre.x - p.x);
    int const dy = std::abs(centre.y - p.y);
    return std::min(dx, width - dx) >= 3 || std::min(dy, height - dy) >= 3;
}

bool safe_step(unswbc::Controller const& ct, unswbc::Direction direction)
{
    auto const* here = ct.get_tile(ct.get_position());
    if (!here || !here->get_edge(direction).is_passable() || here->get_edge(direction).is_portal()) return false;
    auto const* ahead = ct.get_tile(ct.get_position().add_dir(direction));
    return ahead && !ahead->get_dragon();
}

std::array<unswbc::Direction, 4> directions(unswbc::Direction facing);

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

struct Region {
    int size = 0;
    bool reaches_vision_edge = false;
};

Region visible_region(unswbc::Controller const& ct, unswbc::Position start,
    std::optional<unswbc::Position> blocked = std::nullopt)
{
    std::queue<unswbc::Position> queue;
    std::unordered_set<unswbc::Position, unswbc::PositionHash> seen{start};
    queue.push(start);
    Region result;
    while (!queue.empty()) {
        auto const position = queue.front();
        queue.pop();
        auto const* tile = ct.get_tile(position);
        if (!tile) continue;
        ++result.size;
        result.reaches_vision_edge |= vision_edge(ct.get_position(), position);
        for (auto direction : unswbc::Direction::get_direction_list()) {
            if (!tile->get_edge(direction).is_passable() || tile->get_edge(direction).is_portal()) continue;
            auto const next = position.add_dir(direction);
            auto const* next_tile = ct.get_tile(next);
            if (!next_tile || next == blocked || !seen.insert(next).second) continue;
            auto const* part = next_tile->get_dragon();
            if (part && next != start) continue;
            queue.push(next);
        }
    }
    return result;
}

std::optional<unswbc::Direction> choke_trap(unswbc::Controller const& ct)
{
    if (ct.get_length() > 3 || ct.get_unit_count() <= 1) return std::nullopt;
    for (auto const& tile : ct.get_tiles()) {
        auto const* enemy = tile.get_dragon();
        if (!enemy || !enemy->is_head() || enemy->get_team() == ct.get_team()) continue;
        int visible_length = 0;
        for (auto const& seen : ct.get_tiles()) {
            auto const* part = seen.get_dragon();
            visible_length += part && part->get_id() == enemy->get_id();
        }
        if (visible_length <= ct.get_length()) continue;
        auto const open = visible_region(ct, tile.position);
        for (auto direction : directions(ct.get_dir())) {
            if (!safe_step(ct, direction)) continue;
            auto const closed = visible_region(ct, tile.position, ct.get_position().add_dir(direction));
            // A bounded component is a locally verified trap; vision-edge components may have an unseen escape.
            if (!closed.reaches_vision_edge && closed.size <= 6 && open.size >= closed.size + 4)
                return direction;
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

int safe_exits(unswbc::Controller const& ct, unswbc::Position position,
               unswbc::Direction facing)
{
    auto const* tile = ct.get_tile(position);
    if (!tile) return 0;
    int count = 0;
    for (auto direction : directions(facing)) {
        if (direction == facing.get_opposite() || !tile->get_edge(direction).is_passable()
            || tile->get_edge(direction).is_portal()) continue;
        auto const* next = ct.get_tile(position.add_dir(direction));
        count += next && !next->get_dragon();
    }
    return count;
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
        if (aligned && grid_distance(tile.get_position(), next) <= 3) return false;
    }
    return true;
}

int movement_cost(unswbc::Controller const& ct, unswbc::Direction direction)
{
    auto const next = ct.get_position().add_dir(direction);
    int const exits = safe_exits(ct, next, direction);
    int cost = 16 * std::max(0, 2 - exits) - 4 * exits;
    for (auto const& tile : ct.get_tiles()) {
        auto const* dragon = tile.get_dragon();
        if (!dragon || !dragon->is_head() || dragon->get_team() != ct.get_team()
            || dragon->get_id() == ct.get_id()) continue;
        int const proximity = std::max(0, 4 - grid_distance(next, tile.get_position()));
        cost += proximity * (dragon->get_id() < ct.get_id() ? 8 : 3);
    }
    return cost;
}

unswbc::Direction safety_filter(unswbc::Controller const& ct, unswbc::Direction planned)
{
    if (traffic_safe_step(ct, planned)) return planned;
    auto best = planned;
    int best_cost = std::numeric_limits<int>::max();
    for (auto direction : directions(ct.get_dir())) {
        if (!traffic_safe_step(ct, direction)) continue;
        int const cost = movement_cost(ct, direction);
        if (cost < best_cost) {
            best = direction;
            best_cost = cost;
        }
    }
    return best;
}

unswbc::Direction choose_move(unswbc::Controller const& ct,
    std::array<int, 64 * 64> const* last_visit = nullptr,
    std::optional<unswbc::Position> claim = std::nullopt,
    std::optional<unswbc::Position>* chosen_pearl = nullptr,
    bool yield_to_friend = true)
{
    if (chosen_pearl) chosen_pearl->reset();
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
    std::optional<unswbc::Direction> deferred_pearl_move;
    std::optional<unswbc::Position> deferred_pearl;

    while (!queue.empty()) {
        auto const current = queue.front();
        queue.pop();
        auto const* tile = ct.get_tile(current.position);
        if (!tile) continue;

        if (!have_fallback) {
            fallback = current.first;
            have_fallback = true;
        }
        if (tile->has_pearl()) {
            bool friend_is_closer = false;
            for (auto const& seen_tile : ct.get_tiles()) {
                auto const* friend_head = seen_tile.get_dragon();
                if (yield_to_friend && friend_head && friend_head->is_head()
                    && friend_head->get_team() == ct.get_team()
                    && friend_head->get_id() != ct.get_id()
                    && grid_distance(seen_tile.position, current.position) < current.distance) {
                    friend_is_closer = true;
                    break;
                }
            }
            if ((!claim || current.position != *claim) && !friend_is_closer) {
                if (chosen_pearl) *chosen_pearl = current.position;
                return current.first;
            }
            if (!deferred_pearl_move) {
                deferred_pearl_move = current.first;
                deferred_pearl = current.position;
            }
        }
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

    if (deferred_pearl_move) {
        if (chosen_pearl) *chosen_pearl = deferred_pearl;
        return *deferred_pearl_move;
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

    controller.vision = unswbc::Vision({here,
        unswbc::Tile({6, 5}),
        unswbc::Tile({6, 4}, unswbc::DragonPart({6, 4}, 1, unswbc::Team::B, unswbc::Direction::NORTH, true)),
        unswbc::Tile({5, 4}),
        unswbc::Tile({6, 3}, unswbc::DragonPart({6, 3}, 1, unswbc::Team::B, unswbc::Direction::NORTH, false)),
        unswbc::Tile({5, 3}, unswbc::DragonPart({5, 3}, 1, unswbc::Team::B, unswbc::Direction::EAST, false)),
        unswbc::Tile({7, 5}), unswbc::Tile({7, 6}), unswbc::Tile({6, 6}),
        unswbc::Tile({6, 7}), unswbc::Tile({5, 7})});
    controller.length = 2;
    controller.unit_count = 2;
    assert(bot::choke_trap(controller) == unswbc::Direction::EAST);

    bot::PortalScout scout;
    controller.vision = unswbc::Vision({here, north});
    controller.vision.get_tile({5, 5})->get_edge(unswbc::Direction::NORTH) =
        unswbc::Edge(true, unswbc::EdgeType::PORTAL, 7);
    controller.unit_count = 3;
    game.round_num = 1;
    scout.observe(controller, game.round_num);
    assert(!scout.choose(controller, game, 5));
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
    controller.length = 4;
    assert(!scout.choose(controller, game, 0));
    controller.length = 2;
    assert(!scout.choose(controller, game, 25));
    assert(scout.choose(controller, game, 24) == unswbc::Direction::NORTH);
    game.round_num = 45;
    assert(!scout.choose(controller, game, 0)); // Do not loop through the same portal.
    scout.explored.clear();
    controller.length = 3;
    scout.observe(controller, game.round_num);
    assert(!scout.choose(controller, game, 5)); // Growth restores the lower risk rate.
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

    controller.vision = unswbc::Vision({here,
        unswbc::Tile({5, 4}), unswbc::Tile({5, 3}, std::nullopt, 0, true),
        unswbc::Tile({6, 5}), unswbc::Tile({7, 5}, std::nullopt, 0, true),
        unswbc::Tile({6, 3}, unswbc::DragonPart({6, 3}, 2, unswbc::Team::A,
            unswbc::Direction::NORTH, true))});
    assert(bot::choose_move(controller) == unswbc::Direction::EAST);
    assert(bot::choose_move(controller, nullptr, std::nullopt, nullptr, false)
        == unswbc::Direction::NORTH); // The protected scorer keeps first choice.

    game.round_num = 100;
    controller.vision = unswbc::Vision({here,
        unswbc::Tile({5, 4}, std::nullopt, 0, true),
        unswbc::Tile({6, 5}, std::nullopt, 0, true)});
    controller.sonar_messages = {bot::claim_message({5, 4}, 100, 2, unswbc::Team::A)};
    bot::PearlClaim claim;
    claim.receive(controller, game);
    assert(claim.target == unswbc::Position(5, 4) && claim.expires == 102);
    std::optional<unswbc::Position> chosen;
    assert(bot::choose_move(controller, nullptr, claim.target, &chosen) == unswbc::Direction::EAST);
    assert(chosen == unswbc::Position(6, 5));
    controller.vision.get_tile({6, 5})->pearl = false;
    assert(bot::choose_move(controller, nullptr, claim.target, &chosen) == unswbc::Direction::NORTH);
    assert(chosen == unswbc::Position(5, 4)); // Never abandon the only visible pearl.
    game.round_num = 103;
    claim.receive(controller, game);
    assert(!claim.target);
    game.round_num = 100;
    controller.sonar_messages = {
        bot::claim_message({5, 4}, 100, 2, unswbc::Team::B),
        bot::claim_message({5, 4}, 100, 0, unswbc::Team::A),
        bot::claim_message({5, 4}, 101, 2, unswbc::Team::A),
        bot::claim_message({63, 4}, 100, 2, unswbc::Team::A)};
    claim.receive(controller, game);
    assert(!claim.target);
    controller.sonar_messages = {bot::claim_message({6, 5}, 100, 2, unswbc::Team::A)};
    claim.receive(controller, game);
    assert(!claim.target); // Locally consumed claims are ignored.
    return 0;
}
#else
int main()
{
    auto [ct, game] = unswbc::init();
    bot::PortalScout scout;
    bot::Exploration exploration;
    bot::PearlClaim claim;
    while (unswbc::update(ct, game)) {
        claim.receive(ct, game);
        scout.observe(ct, game.get_round_num());
        auto const [width, height] = game.get_map_size();
        bool const scorer = bot::protect_scorer(ct.get_id(), width, height);
        bool const explore = exploration.update(ct, game.get_round_num(),
            !scorer && game.get_round_num() - scout.last_growth >= 12);
        auto const attack = scorer ? std::nullopt : bot::worker_attack(ct);
        auto const trap = scorer || attack ? std::nullopt : bot::choke_trap(ct);
        auto const ordered = bot::directions(ct.get_dir());
        bool const any_safe = std::any_of(ordered.begin(), ordered.end(),
            [&ct](auto direction) { return bot::traffic_safe_step(ct, direction); });
        int const largest_child = ct.get_length() - 2;
        if (!any_safe && bot::can_split(ct.get_length(), largest_child,
                                       ct.get_unit_count(), game.get_unit_limit())) {
            ct.do_split(largest_child);
#ifdef BOT_DEBUG
            ct.set_indicator_string("escape split");
#endif
        } else if (attack) {
            ct.make_move(*attack);
#ifdef BOT_DEBUG
            ct.set_indicator_string("worker head trade");
#endif
        } else if (trap) {
            ct.make_move(*trap);
#ifdef BOT_DEBUG
            ct.set_indicator_string("choke trap");
#endif
        } else if (!scorer && ct.can_split(2)) {
            ct.do_split(2);
#ifdef BOT_DEBUG
            ct.set_indicator_string("split=2");
#endif
        } else {
            auto const portal = scout.choose(ct, game, bot::portal_roll(ct.get_id(), game.get_round_num()));
            if (portal) {
                ct.make_move(*portal);
#ifdef BOT_DEBUG
                ct.set_indicator_string("portal scout");
#endif
                unswbc::end_turn();
                continue;
            }
            std::optional<unswbc::Position> chosen_pearl;
            auto const planned = bot::choose_move(ct, explore ? &exploration.last_visit : nullptr,
                claim.target, &chosen_pearl, !scorer);
            auto const move = bot::safety_filter(ct, planned);
            ct.make_move(move);
            if (chosen_pearl && ct.get_unit_count() > 1)
                ct.send_sonar(bot::claim_message(*chosen_pearl, game.get_round_num(), ct.get_id(), ct.get_team()));
#ifdef BOT_DEBUG
            auto const space = bot::safe_step(ct, move) ? bot::reachable_space(ct, move) : 0;
            ct.set_indicator_string("space=" + std::to_string(space) + " move=" + static_cast<char>(move.value)
                + (explore ? " explore" : "") + (chosen_pearl ? " claim" : "")
                + (claim.target ? " received" : ""));
#endif
        }
        unswbc::end_turn();
    }
    return 0;
}
#endif
