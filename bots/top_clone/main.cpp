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

enum class MapKind { ARENA, BIG_EMPTY, COLOSSEUM, DEFAULT_SMALL, DEFAULT_MAP,
                     QUEEN, SCHOOLTIME, TROPHY, UNKNOWN };

constexpr int scorer_stride(MapKind map, int round, int units)
{
    if (map != MapKind::DEFAULT_MAP) return 5;
    return round >= 350 || units >= 56 ? 5 : 10;
}

constexpr bool freeze_splits(MapKind map, int round, int id)
{
    return map == MapKind::DEFAULT_MAP && round >= 380 && id % 3 == 0;
}

constexpr int split_population_cap(int width, int height)
{
    if (width * height <= 16 * 16 || std::max(width, height) < 40) return 64;
    return std::clamp(width * height / 160, 12, 24);
}

MapKind map_kind(unswbc::Controller const& ct, unswbc::Game const& game)
{
    auto const [width, height] = game.get_map_size();
    if (width == 11 && height == 11) return MapKind::ARENA;
    if (width == 64 && height == 64) return MapKind::BIG_EMPTY;
    if (width == 32 && height == 32) return MapKind::DEFAULT_MAP;
    if (width == 25 && height == 35) return MapKind::QUEEN;
    if (width == 60 && height == 40) return MapKind::SCHOOLTIME;
    if (width == 25 && height == 25) return MapKind::TROPHY;
    if (width == 16 && height == 16) {
        for (auto const& tile : ct.get_tiles())
            for (auto direction : unswbc::Direction::get_direction_list())
                if (tile.get_edge(direction).is_portal()) return MapKind::COLOSSEUM;
        auto const p = ct.get_position();
        return (p == unswbc::Position{0, 0} || p == unswbc::Position{15, 15})
            ? MapKind::COLOSSEUM : MapKind::DEFAULT_SMALL;
    }
    return MapKind::UNKNOWN;
}

std::optional<unswbc::Position> strategic_target(MapKind map, unswbc::Controller const& ct,
                                                  unswbc::Game const& game)
{
    auto const p = ct.get_position();
    int const id = ct.get_id();
    int const round = game.get_round_num();
    bool const team_a = ct.get_team() == unswbc::Team::A;
    switch (map) {
    case MapKind::BIG_EMPTY:
        // Nine opening workers fan into phase-shifted horizontal sweeps.
        return unswbc::Position{(id * 13 + (round / 32) * 16) % 64, 6 + (id * 11) % 52};
    case MapKind::COLOSSEUM: {
        static const std::array targets{unswbc::Position{4, 4}, unswbc::Position{11, 4},
            unswbc::Position{11, 11}, unswbc::Position{4, 11}, unswbc::Position{7, 7},
            unswbc::Position{8, 8}};
        return targets[id % targets.size()];
    }
    case MapKind::DEFAULT_SMALL: {
        static const std::array targets{unswbc::Position{2, 12}, unswbc::Position{12, 3},
            unswbc::Position{10, 5}, unswbc::Position{5, 10}, unswbc::Position{7, 7}};
        return targets[id % targets.size()];
    }
    case MapKind::DEFAULT_MAP: {
        static const std::array targets{unswbc::Position{3, 3}, unswbc::Position{28, 3},
            unswbc::Position{28, 28}, unswbc::Position{3, 28}, unswbc::Position{15, 15},
            unswbc::Position{20, 20}};
        return targets[id % targets.size()];
    }
    case MapKind::QUEEN: {
        bool const cross = id % 2 == 0;
        if (team_a && cross && p.y < 20) return unswbc::Position{4, 3};
        if (!team_a && cross && p.y > 15) return unswbc::Position{21, 31};
        return p.y < 17 ? unswbc::Position{15 + id % 4, 2}
                        : unswbc::Position{8 + id % 2, 32};
    }
    case MapKind::SCHOOLTIME: {
        static const std::array<unswbc::Position, 32> targets{{
            unswbc::Position{9,18}, {38,10}, {49,22}, {29,36}, {22,25}, {4,17},
            {32,35}, {47,14}, {12,14}, {31,13}, {16,19}, {43,19},
            {28,34}, {58,11}, {10,22}, {26,22}, {30,38}, {17,1},
            {42,1}, {8,2}, {51,2}, {14,3}, {43,28}, {24,4},
            {35,4}, {9,5}, {45,5}, {33,9}, {26,9}, {52,9},
            {20,31}, {39,31}}};
        if (id < 6) {
            static const std::array opening{unswbc::Position{9,18}, unswbc::Position{15,10},
                unswbc::Position{29,36}};
            auto target = opening[id / 2];
            if (!team_a) target.x = 59 - target.x;
            return target;
        }
        return targets[id % targets.size()];
    }
    case MapKind::TROPHY:
        if (p.y > 12) return unswbc::Position{12, 21};
        if (p.x >= 9 && p.x <= 15 && p.y <= 7) return unswbc::Position{12 + id % 3, 9};
        return team_a ? unswbc::Position{4, 3} : unswbc::Position{20, 3};
    case MapKind::ARENA:
    case MapKind::UNKNOWN: return std::nullopt; // Keep the Arena policy that won the replay.
    }
    return std::nullopt;
}

std::optional<unswbc::Direction> strategic_portal(MapKind map, unswbc::Controller const& ct,
                                                   int round, int last_crossing)
{
    if (round - last_crossing < 4 || map == MapKind::ARENA || map == MapKind::BIG_EMPTY
        || map == MapKind::DEFAULT_SMALL || map == MapKind::UNKNOWN) return std::nullopt;
    auto const p = ct.get_position();
    bool use = map == MapKind::COLOSSEUM || map == MapKind::DEFAULT_MAP || map == MapKind::SCHOOLTIME;
    if (map == MapKind::TROPHY) use = p == unswbc::Position{12, 21};
    if (map == MapKind::QUEEN)
        use = p == unswbc::Position{4, 3} || p == unswbc::Position{21, 31}
            || p == unswbc::Position{15, 1} || p == unswbc::Position{16, 1}
            || p == unswbc::Position{8, 33} || p == unswbc::Position{20, 31};
    auto const* here = ct.get_tile(p);
    if (!use || !here) return std::nullopt;
    for (auto direction : unswbc::Direction::get_direction_list())
        if (here->get_edge(direction).is_portal()) return direction;
    return std::nullopt;
}

int strategic_split_size(MapKind map, unswbc::Controller const& ct,
                         unswbc::Game const& game, bool scorer_child)
{
    auto const [width, height] = game.get_map_size();
    if (ct.get_unit_count() >= split_population_cap(width, height)) return 0;
    if (freeze_splits(map, game.get_round_num(), ct.get_id())) return 0;
    if (map == MapKind::ARENA) return 2;
    // The replay policy builds workers first, then leaves a length-two parent
    // and turns the accumulated remainder into a scorer near saturation.
    if (map != MapKind::TROPHY
        && (game.get_round_num() >= 100 || ct.get_unit_count() >= 32)) {
        if (scorer_child) return 0;
        if (ct.get_id() % scorer_stride(map, game.get_round_num(), ct.get_unit_count()) == 0)
            return ct.get_length() >= 6 ? ct.get_length() - 2 : 0;
        return 2;
    }
    return 2;
}

// Passable-edge bitmap for the fixed 60x40 Schooltime map. Four edges are
// packed in each hex digit. Portals are listed separately below.
constexpr std::string_view school_h =
    "000000000000000fffffffffffffffff7efffffff7effffffffffffffffff97efff0fff7e9fffffff7fefffffff9fffffffffff9ffffffffffffffffffc78fffff1e3fffffb5f7fefadfffff4ddf801fbb2ffe8fe755faae7f1753f08a9f9510fcabb7f3d7febcfedd97fbc68f163dfe968f77d76ebeef16ff077ddfbbee0ff95ba0e666705da9fbbdc2dfb43bddf9bfefdaf5bf7fd9f50fcda95b3f0affefff2cf34fff7ffffffff9ffffffff1f3ebfffd7cf8ff6fbdff0ffbdf6f73f3bf7fefdcfcefbf7ffcf3ffefdff3f3f7bfdefcfcff508efffff710af79f7abfffd5ef9ef6eccfbfdf3376ff6ece7ef7e7376f3fee9bf9fd977fcde1f6776ee6f87b7cf7cfcf3f3ef3ef308f7fffef10cffffffbfffdfffffffffffffffffffffffffbfffdffffffffff7ef7effffffffffffffffffff";
constexpr std::string_view school_v =
    "fffffffffffffffffffffffffffffffff5ffffffff5fffffbefffffffbefff5fffffeeffff5ffbeffffebffffbefffffffd7fffffffffffffbfeffffffffa77f7fdfddbefff563dfddf563dffff3fbbd7bbf9fff4bffbb479eeff6933eeb9fee3bfe89ffde7dfebf5fbdf7dfe97dff7d3fe7dffff3dbae5efffffde6ed75d7fce6fb66aff9ffcff23b6df7b6eefecadf7df97757af2757fcffdfff9b5b3fff7fbfffeffbeffbfffeffffffffffffffff6fdefffffbd7bff6f7bffeefbdfdef6c6cefaafb1b1bfdbfedbc7a7feb7fbdf7bbfdfe6ffde75f757fbfd5df5dfdff7777777fffdf713afed7feb81df7fffedefbdbff7fbede57f5fd5f6fabbffdddffdddffe6defdabffbb6ff6dbfffdbfffedfffefffffbfffbffffffffff7fff7fffffffffffdff7ffffffffffffefbffffff";

constexpr int hex_value(char c) { return c <= '9' ? c - '0' : c - 'a' + 10; }
constexpr bool packed_edge(std::string_view data, int index)
{
    return hex_value(data[index / 4]) & (1 << (index % 4));
}

struct PortalMark { int x, y; char side; };
struct PortalPair { PortalMark a, b; };

static const std::array school_portals{
    PortalPair{{11,25,'W'},{29,25,'W'}}, PortalPair{{31,25,'W'},{49,25,'W'}},
    PortalPair{{10,14,'W'},{40,19,'W'}}, PortalPair{{50,14,'W'},{20,19,'W'}},
    PortalPair{{21,11,'N'},{46,18,'N'}}, PortalPair{{38,11,'N'},{13,18,'N'}},
    PortalPair{{25,16,'N'},{22,23,'N'}}, PortalPair{{34,16,'N'},{37,23,'N'}},
    PortalPair{{42,12,'W'},{15,21,'W'}}, PortalPair{{18,12,'W'},{45,21,'W'}},
    PortalPair{{58,11,'W'},{1,21,'W'}}, PortalPair{{2,11,'W'},{59,21,'W'}}};

unswbc::Position school_adjacent(unswbc::Position p, char direction)
{
    if (direction == 'N') p.y = (p.y + 39) % 40;
    if (direction == 'S') p.y = (p.y + 1) % 40;
    if (direction == 'W') p.x = (p.x + 59) % 60;
    if (direction == 'E') p.x = (p.x + 1) % 60;
    return p;
}

std::optional<unswbc::Position> school_portal_exit(unswbc::Position p, char direction)
{
    auto cross = [&](PortalMark from, PortalMark to) -> std::optional<unswbc::Position> {
        char const opposite = from.side == 'N' ? 'S' : 'E';
        if (p == unswbc::Position{from.x, from.y} && direction == from.side)
            return school_adjacent({to.x, to.y}, to.side);
        if (p == school_adjacent({from.x, from.y}, from.side) && direction == opposite)
            return unswbc::Position{to.x, to.y};
        return std::nullopt;
    };
    for (auto const& portal : school_portals) {
        if (auto exit = cross(portal.a, portal.b)) return exit;
        if (auto exit = cross(portal.b, portal.a)) return exit;
    }
    return std::nullopt;
}

std::optional<unswbc::Position> school_next(unswbc::Position p, unswbc::Direction direction)
{
    if (auto exit = school_portal_exit(p, direction.value)) return exit;
    int index = 0;
    switch (direction.value) {
    case 'N': index = p.y * 60 + p.x; return packed_edge(school_h, index) ? std::optional(school_adjacent(p, 'N')) : std::nullopt;
    case 'S': index = (p.y + 1) * 60 + p.x; return packed_edge(school_h, index) ? std::optional(school_adjacent(p, 'S')) : std::nullopt;
    case 'W': index = p.y * 61 + p.x; return packed_edge(school_v, index) ? std::optional(school_adjacent(p, 'W')) : std::nullopt;
    default: index = p.y * 61 + p.x + 1; return packed_edge(school_v, index) ? std::optional(school_adjacent(p, 'E')) : std::nullopt;
    }
}

std::optional<unswbc::Direction> school_route(unswbc::Controller const& ct, unswbc::Position target)
{
    struct Node { unswbc::Position position; unswbc::Direction first; };
    std::array<bool, 60 * 40> seen{};
    std::queue<Node> queue;
    auto const start = ct.get_position();
    seen[start.y * 60 + start.x] = true;
    std::array const ordered{ct.get_dir(), ct.get_dir().get_left(), ct.get_dir().get_right(),
                             ct.get_dir().get_opposite()};
    for (auto direction : ordered) {
        auto next = school_next(start, direction);
        if (!next || seen[next->y * 60 + next->x]) continue;
        auto const* visible = ct.get_tile(*next);
        if (visible && visible->get_dragon()) continue;
        if (*next == target) return direction;
        seen[next->y * 60 + next->x] = true;
        queue.push({*next, direction});
    }
    while (!queue.empty()) {
        auto const current = queue.front();
        queue.pop();
        for (auto direction : unswbc::Direction::get_direction_list()) {
            auto next = school_next(current.position, direction);
            if (!next || seen[next->y * 60 + next->x]) continue;
            if (*next == target) return current.first;
            seen[next->y * 60 + next->x] = true;
            queue.push({*next, current.first});
        }
    }
    return std::nullopt;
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

bool forced_contact_map()
{
    auto const [width, height] = unswbc::game->get_map_size();
    return width * height <= 16 * 16;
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
        // Equal head trades erase one collector from each side and do not
        // improve the longest-dragon objective. Sacrifice a short worker only
        // when the visible body proves an exchange-rate advantage.
        int const required_gain = forced_contact_map() ? 0 : 2;
        if (visible_length >= ct.get_length() + required_gain) return direction;
    }
    return std::nullopt;
}

constexpr int KAMIKAZE_POPULATION = 48;

std::optional<std::vector<unswbc::Direction>> kamikaze_sprint(
    unswbc::Controller const& ct, unswbc::Game const& game)
{
    auto const [width, height] = game.get_map_size();
    if (width * height > 625 || ct.get_unit_count() <= KAMIKAZE_POPULATION || ct.get_id() % 3
        || protect_scorer(ct.get_id(), width, height) || ct.get_length() < 3
        || ct.get_length() > 4 || ct.get_unit_count() <= 1) return std::nullopt;

    struct Node {
        int estimate;
        unswbc::Position position;
        std::vector<unswbc::Direction> path;
        bool operator<(Node const& other) const { return estimate > other.estimate; }
    };
    std::optional<std::vector<unswbc::Direction>> chase;
    int best_chase = std::numeric_limits<int>::max();
    for (auto const& tile : ct.get_tiles()) {
        auto const* enemy = tile.get_dragon();
        if (!enemy || !enemy->is_head() || enemy->get_team() == ct.get_team()
            || grid_distance(ct.get_position(), tile.position) <= 1) continue;
        std::priority_queue<Node> queue;
        std::unordered_map<unswbc::Position, int, unswbc::PositionHash> distance;
        queue.push({grid_distance(ct.get_position(), tile.position), ct.get_position(), {}});
        distance[ct.get_position()] = 0;
        while (!queue.empty()) {
            auto current = queue.top();
            queue.pop();
            int const steps = static_cast<int>(current.path.size());
            if (current.position == tile.position && steps >= 2) return current.path;
            if (steps >= std::min(3, ct.get_length() - 1)) continue;
            for (auto direction : directions(steps ? current.path.back() : ct.get_dir())) {
                auto const facing = steps ? current.path.back() : ct.get_dir();
                if (direction == facing.get_opposite()) continue;
                auto const* here = ct.get_tile(current.position);
                if (!here || !here->get_edge(direction).is_passable()
                    || here->get_edge(direction).is_portal()) continue;
                auto const next = current.position.add_dir(direction);
                auto const* destination = ct.get_tile(next);
                if (!destination) continue;
                auto const* part = destination->get_dragon();
                if (part && next != tile.position) continue;
                int const next_steps = steps + 1;
                auto [it, inserted] = distance.emplace(next, next_steps);
                if (!inserted && it->second <= next_steps) continue;
                it->second = next_steps;
                auto path = current.path;
                path.push_back(direction);
                int const remaining = grid_distance(next, tile.position);
                if (next_steps >= 2 && remaining + 2 <= grid_distance(ct.get_position(), tile.position)
                    && remaining < best_chase) best_chase = remaining, chase = path;
                queue.push({next_steps + remaining, next, std::move(path)});
            }
        }
    }
    return game.get_round_num() < 450 ? chase : std::nullopt;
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
    // Counterfactual one-ply kernel: after we occupy `next`, any visible
    // enemy head one step away can choose a mutual kill later in the round or
    // on its next turn. Treat that response as unsafe for every role; an
    // explicitly profitable worker_attack is executed before this filter.
    if (!forced_contact_map() || ct.get_length() >= 4) {
        for (auto const& tile : ct.get_tiles()) {
            auto const* dragon = tile.get_dragon();
            if (dragon && dragon->is_head() && dragon->get_team() != ct.get_team()
                && grid_distance(next, tile.position) <= 1) {
#if defined(TACTIC) && (TACTIC == 7 || TACTIC == 8)
                bool attack_edge = false;
                for (auto d : unswbc::Direction::get_direction_list())
                    if (tile.position.add_dir(d) == next && tile.get_edge(d).is_passable()
                        && !tile.get_edge(d).is_portal()) attack_edge = true;
                if (!attack_edge) continue;
#endif
                return false;
            }
        }
    }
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
    bool yield_to_friend = true,
    std::optional<unswbc::Position> target = std::nullopt)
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
    int target_distance = std::numeric_limits<int>::max();
    std::optional<unswbc::Direction> explore_move;
    std::optional<unswbc::Direction> target_move;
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
        if (target) {
            int const distance = grid_distance(current.position, *target);
            if (distance < target_distance) {
                target_distance = distance;
                target_move = current.first;
            }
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
    if (target_move) return *target_move;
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

#include "tactics.hpp"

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
    static_assert(bot::scorer_stride(bot::MapKind::DEFAULT_MAP, 349, 55) == 10);
    static_assert(bot::scorer_stride(bot::MapKind::DEFAULT_MAP, 350, 1) == 5);
    static_assert(bot::scorer_stride(bot::MapKind::DEFAULT_MAP, 1, 56) == 5);
    static_assert(bot::scorer_stride(bot::MapKind::QUEEN, 1, 1) == 5);
    static_assert(!bot::freeze_splits(bot::MapKind::DEFAULT_MAP, 379, 3));
    static_assert(bot::freeze_splits(bot::MapKind::DEFAULT_MAP, 380, 3));
    static_assert(!bot::freeze_splits(bot::MapKind::DEFAULT_MAP, 380, 2));
    static_assert(!bot::freeze_splits(bot::MapKind::QUEEN, 500, 3));
    static_assert(bot::split_population_cap(16, 16) == 64);
    static_assert(bot::split_population_cap(32, 32) == 64);
    static_assert(bot::split_population_cap(60, 40) == 15);
    static_assert(bot::split_population_cap(64, 64) == 24);
    static_assert(!bot::packed_edge(bot::school_h, 0));
    static_assert(bot::packed_edge(bot::school_v, 0));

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
    game.width = game.height = 32;
    controller.vision = unswbc::Vision({here,
        unswbc::Tile({5, 4}, unswbc::DragonPart({5, 4}, 1, unswbc::Team::B, unswbc::Direction::NORTH, true)),
        unswbc::Tile({5, 3}, unswbc::DragonPart({5, 3}, 1, unswbc::Team::B, unswbc::Direction::NORTH, false))});
    assert(!bot::worker_attack(controller));
    controller.vision.tiles.push_back(unswbc::Tile({5, 2}, unswbc::DragonPart(
        {5, 2}, 1, unswbc::Team::B, unswbc::Direction::NORTH, false)));
    controller.vision.tiles.push_back(unswbc::Tile({5, 1}, unswbc::DragonPart(
        {5, 1}, 1, unswbc::Team::B, unswbc::Direction::NORTH, false)));
    assert(bot::worker_attack(controller).has_value());
    controller.unit_count = 1;
    assert(!bot::worker_attack(controller));
    controller.unit_count = 2;
    game.width = game.height = 10;
    controller.vision = unswbc::Vision({here,
        unswbc::Tile({5, 4}, unswbc::DragonPart({5, 4}, 1, unswbc::Team::B, unswbc::Direction::NORTH, true)),
        unswbc::Tile({5, 3}, unswbc::DragonPart({5, 3}, 1, unswbc::Team::B, unswbc::Direction::NORTH, false))});
    assert(bot::worker_attack(controller).has_value());
    controller.vision.get_tile({5, 4})->dragon_part->team = unswbc::Team::A;
    assert(!bot::worker_attack(controller));

    controller.length = 3;
    controller.unit_count = 49;
    controller.head.dir = unswbc::Direction::EAST;
    game.round_num = 100;
    controller.vision = unswbc::Vision({here, unswbc::Tile({6, 5}),
        unswbc::Tile({7, 5}, unswbc::DragonPart({7, 5}, 2, unswbc::Team::B,
            unswbc::Direction::WEST, true))});
    auto const kamikaze = bot::kamikaze_sprint(controller, game);
    assert(kamikaze && kamikaze->size() == 2);
    controller.unit_count = 48;
    assert(!bot::kamikaze_sprint(controller, game));
    controller.length = 2;
    controller.unit_count = 2;
    controller.head.dir = unswbc::Direction::NORTH;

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
    game.width = 60;
    game.height = 40;
    controller.head.position = {23, 3};
    controller.head.dir = unswbc::Direction::SOUTH;
    controller.vision = unswbc::Vision({unswbc::Tile({23, 3})});
    assert(bot::school_route(controller, {29, 36}).has_value());
    return 0;
}
#else
int main()
{
    auto [ct, game] = unswbc::init();
    bot::Exploration exploration;
    int last_portal = -1000;
    static bot::HarvestKernel harvest;
    int age = 0;
    bool scorer_child = false;
    while (unswbc::update(ct, game)) {
        auto const map = bot::map_kind(ct, game);
        if (age == 0 && map != bot::MapKind::TROPHY
            && (game.get_round_num() >= 100 || ct.get_unit_count() >= 32)
            && ct.get_length() > 2) scorer_child = true;
        // Devil was the only official v16 win and is also the only active map
        // without a memorised target table. Use observed countdowns and local
        // frontier memory by default. Retain Schooltime's verified maze router
        // and Big Empty's deconflicted sweep, the one route that beat online
        // allocation in both colours.
        auto const target = map == bot::MapKind::SCHOOLTIME || map == bot::MapKind::BIG_EMPTY
            ? bot::strategic_target(map, ct, game) : std::nullopt;
        // A large child born after expansion starts with fresh memory but can
        // infer its scorer role from that first state. v15 detected this role
        // only to stop splitting, then still attacked and yielded its pearls.
        bool const scorer = scorer_child;
        bool const explore = exploration.update(ct, game.get_round_num(),
            !scorer && !target.has_value());
        auto const hunt = TACTIC == 1 ? bot::head_hunt(ct, scorer) : std::nullopt;
        auto const escape = TACTIC == 2 || TACTIC == 6 || TACTIC == 7 ? bot::escape_sprint(ct) : std::nullopt;
        auto const kamikaze = scorer ? std::nullopt : bot::kamikaze_sprint(ct, game);
        auto const attack = kamikaze ? std::nullopt : map == bot::MapKind::ARENA || ct.get_unit_count() >= 16
            ? bot::worker_attack(ct) : std::nullopt;
        auto const trap = scorer || kamikaze || attack ? std::nullopt : bot::choke_trap(ct);
        auto const ordered = bot::directions(ct.get_dir());
        bool const any_safe = std::any_of(ordered.begin(), ordered.end(),
            [&ct](auto direction) { return bot::traffic_safe_step(ct, direction); });
        int const largest_child = ct.get_length() - 2;
        if (hunt || escape) {
            ct.make_moves(hunt ? *hunt : *escape);
#ifdef BOT_DEBUG
            ct.set_indicator_string(hunt ? "hunt visible scorer" : "sprint escape");
#endif
        } else if (!any_safe && bot::can_split(ct.get_length(), largest_child,
                                       ct.get_unit_count(), game.get_unit_limit())) {
            ct.do_split(largest_child);
#ifdef BOT_DEBUG
            ct.set_indicator_string("escape split");
#endif
        } else if (kamikaze) {
            ct.make_moves(*kamikaze);
#ifdef BOT_DEBUG
            ct.set_indicator_string("excess kamikaze sprint");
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
        } else if (auto const split = bot::strategic_split_size(map, ct, game, scorer_child);
                   ct.can_split(split) && !((TACTIC == 3 || TACTIC == 6 || TACTIC == 7) && game.get_round_num() >= 400 && ct.get_unit_count() >= 4)) {
            ct.do_split(split);
#ifdef BOT_DEBUG
            ct.set_indicator_string("split=2");
#endif
        } else {
            auto const portal = bot::strategic_portal(map, ct, game.get_round_num(), last_portal);
            if (portal) {
                ct.make_move(*portal);
                last_portal = game.get_round_num();
#ifdef BOT_DEBUG
                ct.set_indicator_string("portal scout");
#endif
                ++age;
                unswbc::end_turn();
                continue;
            }
            std::optional<unswbc::Position> chosen_pearl;
            auto planned = bot::choose_move(ct, explore ? &exploration.last_visit : nullptr,
                std::nullopt, &chosen_pearl, !scorer, target);
            if (map == bot::MapKind::SCHOOLTIME && target && !chosen_pearl)
                if (auto route = bot::school_route(ct, *target)) planned = *route;
            if (TACTIC == 4 || ((TACTIC == 5 || TACTIC == 6 || TACTIC == 7) && !scorer && ct.get_length() <= 4))
                planned = harvest.choose(ct, game.get_round_num(), planned);
            auto const move = bot::safety_filter(ct, planned);
            ct.make_move(move);
#ifdef BOT_DEBUG
            auto const space = bot::safe_step(ct, move) ? bot::reachable_space(ct, move) : 0;
            ct.set_indicator_string("space=" + std::to_string(space) + " move=" + static_cast<char>(move.value)
                + (explore ? " explore" : "") + (chosen_pearl ? " pearl" : "")
                + (target ? " route" : ""));
#endif
        }
        ++age;
        unswbc::end_turn();
    }
    return 0;
}
#endif
