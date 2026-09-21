#include "helper.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <limits>
#include <optional>
#include <queue>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace bot {

using unswbc::Controller;
using unswbc::Direction;
using unswbc::DragonPart;
using unswbc::Game;
using unswbc::Position;
using unswbc::PositionHash;
using unswbc::Tile;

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

std::array<Direction, 4> directions(Direction facing)
{
    return {facing, facing.get_left(), facing.get_right(), facing.get_opposite()};
}

int chebyshev(Position a, Position b)
{
    return std::max(std::abs(a.x - b.x), std::abs(a.y - b.y));
}

// ---- mode + role ------------------------------------------------------
//
// LENGTH mode protects one scorer per team half (id 0/1) on maps big and
// sparse enough that the scorer can stay out of the fight; everyone else is
// an expendable worker. ELIMINATION mode drops the protected scorer
// entirely and lets every dragon split for headcount, because small or
// portal-dense maps force constant contact where one big committed snake is
// just an easy target (verified locally: split-all beats a single scorer on
// small maps, but loses on large open ones -- see docs/research.md).

enum class Mode { LENGTH, ELIMINATION };
enum class Role { SCORER, WORKER, FARMER, HUNTER };

constexpr int FARMER_MODULUS = 3;
constexpr int PORTAL_DENSE_THRESHOLD = 3;
constexpr int LENGTH_MODE_UNIT_CAP = 4;

// Portals are hidden until seen, so "dense" is our own running lower bound
// from everything this dragon has personally observed, not a true count.
std::unordered_set<int> g_seen_portal_ids;

void observe_portals(Controller const& ct)
{
    for (auto const& tile : ct.get_tiles())
        for (auto direction : Direction::get_direction_list())
            if (tile.get_edge(direction).is_portal()) g_seen_portal_ids.insert(tile.get_edge(direction).get_portal_id());
}

bool portal_dense()
{
    return static_cast<int>(g_seen_portal_ids.size()) >= PORTAL_DENSE_THRESHOLD;
}

Mode mode_for(Game const& game)
{
    auto const [width, height] = game.get_map_size();
    bool const large_and_sparse = width * height >= 32 * 32 && !portal_dense();
    return large_and_sparse ? Mode::LENGTH : Mode::ELIMINATION;
}

Role role_for(int dragon_id, Mode mode)
{
    if (mode == Mode::LENGTH) return dragon_id < 2 ? Role::SCORER : Role::WORKER;
    return dragon_id % FARMER_MODULUS == 0 ? Role::FARMER : Role::HUNTER;
}

bool is_expendable(Role role)
{
    return role != Role::SCORER;
}

// ---- portal landing memory --------------------------------------------
//
// Portal exits are hidden and the two paired edges can be anywhere on the
// map, so there is no safe geometric formula for "the tile past a portal"
// (see mechanics.md trap #2). Instead we learn empirically: whenever we
// actually cross a specific (tile, direction) portal edge, the engine's next
// turn tells us exactly where we landed. That fact is static for the rest of
// this dragon's life, so we cache it and reuse it once the landing tile is
// something we can currently see and verify is unoccupied.

struct PortalCrossing {
    Position from;
    Direction dir;
    bool operator==(PortalCrossing const& other) const { return from == other.from && dir == other.dir; }
};

struct PortalCrossingHash {
    std::size_t operator()(PortalCrossing const& crossing) const
    {
        return PositionHash{}(crossing.from) ^ (static_cast<std::size_t>(crossing.dir.value) << 1U);
    }
};

std::unordered_map<PortalCrossing, Position, PortalCrossingHash> g_known_portal_landing;
std::optional<PortalCrossing> g_pending_portal_crossing;

void learn_portal_landing(Position landed_at)
{
    if (!g_pending_portal_crossing) return;
    g_known_portal_landing[*g_pending_portal_crossing] = landed_at;
    g_pending_portal_crossing.reset();
}

void note_if_crossing_portal(Controller const& ct, Position from, Direction dir)
{
    auto const* tile = ct.get_tile(from);
    if (tile && tile->get_edge(dir).is_portal()) g_pending_portal_crossing = PortalCrossing{from, dir};
}

// ---- local BFS pathfinding with pocket avoidance and portal reuse -----

struct Branch {
    Direction first{Direction::NORTH};
    int area = 0;
    bool has_pearl = false;
    int pearl_distance = std::numeric_limits<int>::max();
    int best_countdown = std::numeric_limits<int>::max();
    int countdown_distance = std::numeric_limits<int>::max();
    int enemy_head_distance = std::numeric_limits<int>::max();
};

struct Fallback {
    Direction direction{Direction::NORTH};
    bool verified = false;
};

struct SurveyResult {
    std::vector<Branch> branches;
    std::optional<Fallback> unverified_portal;
    std::optional<Direction> blind_edge;
    std::optional<Direction> body_blocked_edge;
};

bool cardinal_open(Tile const& tile, Direction direction)
{
    return tile.get_edge(direction).is_passable() && !tile.get_edge(direction).is_portal();
}

SurveyResult survey(Controller const& ct)
{
    struct Node {
        Position position;
        Direction first;
        int distance;
    };

    SurveyResult result;
    std::unordered_map<Direction::Value, std::size_t> branch_index;
    auto const branch_for = [&](Direction first) -> Branch& {
        auto [it, inserted] = branch_index.try_emplace(first.value, result.branches.size());
        if (inserted) result.branches.push_back(Branch{first});
        return result.branches[it->second];
    };

    std::queue<Node> queue;
    std::unordered_set<Position, PositionHash> seen{ct.get_position()};
    auto const* origin = ct.get_tile(ct.get_position());
    if (!origin) return result;

    for (auto direction : directions(ct.get_dir())) {
        if (!cardinal_open(*origin, direction)) {
            auto const& edge = origin->get_edge(direction);
            if (edge.is_portal()) {
                auto const known = g_known_portal_landing.find(PortalCrossing{ct.get_position(), direction});
                if (known != g_known_portal_landing.end()) {
                    auto const* landing_tile = ct.get_tile(known->second);
                    if (landing_tile && !landing_tile->get_dragon()) {
                        if (seen.insert(known->second).second) queue.push({known->second, direction, 1});
                        continue;
                    }
                    if (!result.unverified_portal) result.unverified_portal = Fallback{direction, false};
                    continue;
                }
                if (!result.blind_edge) result.blind_edge = direction;
            }
            continue;
        }
        auto const next = ct.get_position().add_dir(direction);
        auto const* next_tile = ct.get_tile(next);
        if (!next_tile) continue;
        if (next_tile->get_dragon()) {
            if (!result.body_blocked_edge) result.body_blocked_edge = direction;
            continue;
        }
        if (seen.insert(next).second) queue.push({next, direction, 1});
    }

    while (!queue.empty()) {
        auto const current = queue.front();
        queue.pop();
        auto const* tile = ct.get_tile(current.position);
        if (!tile) continue;

        auto& branch = branch_for(current.first);
        branch.area++;
        if (tile->has_pearl() && current.distance < branch.pearl_distance) {
            branch.has_pearl = true;
            branch.pearl_distance = current.distance;
        }
        if (tile->get_pearl_time() >= 0
            && std::pair(tile->get_pearl_time(), current.distance) < std::pair(branch.best_countdown, branch.countdown_distance)) {
            branch.best_countdown = tile->get_pearl_time();
            branch.countdown_distance = current.distance;
        }
        if (auto const* dragon = tile->get_dragon(); dragon && dragon->is_head() && dragon->get_team() != ct.get_team()) {
            branch.enemy_head_distance = std::min(branch.enemy_head_distance, current.distance);
        }

        for (auto direction : directions(ct.get_dir())) {
            if (!cardinal_open(*tile, direction)) {
                auto const& edge = tile->get_edge(direction);
                if (!edge.is_portal()) continue;
                auto const known = g_known_portal_landing.find(PortalCrossing{current.position, direction});
                if (known == g_known_portal_landing.end()) continue;
                auto const* landing_tile = ct.get_tile(known->second);
                if (!landing_tile || landing_tile->get_dragon() || !seen.insert(known->second).second) continue;
                queue.push({known->second, current.first, current.distance + 1});
                continue;
            }
            auto const next = current.position.add_dir(direction);
            auto const* next_tile = ct.get_tile(next);
            if (!next_tile || next_tile->get_dragon() || !seen.insert(next).second) continue;
            queue.push({next, current.first, current.distance + 1});
        }
    }

    return result;
}

Branch const* pick_best(std::vector<Branch> const& branches, bool seek_enemies, int area_threshold,
                         std::optional<Direction> alert_direction = std::nullopt)
{
    Branch const* best = nullptr;
    auto const consider = [&](auto&& better_than_current) {
        for (auto const& branch : branches) {
            if (branch.area < area_threshold) continue;
            if (!best || better_than_current(branch, *best)) best = &branch;
        }
    };

    consider([](Branch const& a, Branch const& b) {
        return a.has_pearl && (!b.has_pearl || a.pearl_distance < b.pearl_distance);
    });
    if (best && best->has_pearl) return best;

    if (seek_enemies) {
        consider([](Branch const& a, Branch const& b) {
            bool const a_has = a.enemy_head_distance != std::numeric_limits<int>::max();
            bool const b_has = b.enemy_head_distance != std::numeric_limits<int>::max();
            return a_has && (!b_has || a.enemy_head_distance < b.enemy_head_distance);
        });
        if (best && best->enemy_head_distance != std::numeric_limits<int>::max()) return best;
    }

    // Nothing directly visible is worth pursuing: lean toward a relayed
    // sonar alert's rough direction if that branch actually exists and has
    // real room, purely as a weak tiebreak, never overriding real info.
    if (alert_direction) {
        for (auto const& branch : branches) {
            if (branch.area >= area_threshold && branch.first == *alert_direction) return &branch;
        }
    }

    consider([](Branch const& a, Branch const& b) {
        return std::pair(a.best_countdown, a.countdown_distance) < std::pair(b.best_countdown, b.countdown_distance);
    });
    return best;
}

// ---- short lookahead path search, used only for rare tactical sprints -

std::optional<std::vector<Direction>> bfs_path(Controller const& ct, Position target, int max_depth)
{
    struct Node {
        Position position;
        std::vector<Direction> path;
    };

    if (ct.get_position() == target) return std::vector<Direction>{};

    std::queue<Node> queue;
    std::unordered_set<Position, PositionHash> seen{ct.get_position()};
    queue.push({ct.get_position(), {}});

    while (!queue.empty()) {
        auto current = std::move(queue.front());
        queue.pop();
        if (static_cast<int>(current.path.size()) >= max_depth) continue;

        auto const* tile = ct.get_tile(current.position);
        if (!tile) continue;

        for (auto direction : Direction::get_direction_list()) {
            if (!cardinal_open(*tile, direction)) continue;
            auto const next = current.position.add_dir(direction);
            if (next == target) {
                auto path = current.path;
                path.push_back(direction);
                return path;
            }
            auto const* next_tile = ct.get_tile(next);
            if (!next_tile || next_tile->get_dragon() || !seen.insert(next).second) continue;
            auto path = current.path;
            path.push_back(direction);
            queue.push({next, std::move(path)});
        }
    }
    return std::nullopt;
}

// A depth-limited exploration (<=3 steps, no revisits within one path) that
// looks for a sprint whose pearls fully offset its length cost (net >= 0)
// AND is contested -- a visible enemy is at least as close to one of those
// pearls as we are, so waiting and walking there normally risks losing it.
// This is the only sprint the scorer role is allowed to take besides a
// trapped-escape, since an uncontested sweep is strictly worse than just
// walking to the same pearls turn by turn (walking has no sprint tax).
void explore_sweep(Controller const& ct, Position position, std::vector<Direction>& path, int pearls,
                    std::vector<Position>& pearl_positions, std::vector<Position>& visited, int max_depth,
                    std::optional<std::vector<Direction>>& best, int& best_net)
{
    int const steps = static_cast<int>(path.size());
    if (steps >= 2) {
        int const net = pearls - (steps - 1);
        if (net >= 0 && net > best_net) {
            bool contested = false;
            for (auto const& pearl_pos : pearl_positions) {
                int const our_distance = chebyshev(ct.get_position(), pearl_pos);
                for (auto const& tile : ct.get_tiles()) {
                    auto const* dragon = tile.get_dragon();
                    if (!dragon || dragon->get_team() == ct.get_team()) continue;
                    if (chebyshev(tile.get_position(), pearl_pos) <= our_distance) {
                        contested = true;
                        break;
                    }
                }
                if (contested) break;
            }
            if (contested) {
                best = path;
                best_net = net;
            }
        }
    }
    if (steps >= max_depth) return;
    auto const* tile = ct.get_tile(position);
    if (!tile) return;

    for (auto direction : Direction::get_direction_list()) {
        if (!cardinal_open(*tile, direction)) continue;
        auto const next = position.add_dir(direction);
        if (std::find(visited.begin(), visited.end(), next) != visited.end()) continue;
        auto const* next_tile = ct.get_tile(next);
        if (!next_tile || next_tile->get_dragon()) continue;

        bool const ate_pearl = next_tile->has_pearl();
        path.push_back(direction);
        visited.push_back(next);
        if (ate_pearl) pearl_positions.push_back(next);
        explore_sweep(ct, next, path, pearls + (ate_pearl ? 1 : 0), pearl_positions, visited, max_depth, best, best_net);
        if (ate_pearl) pearl_positions.pop_back();
        visited.pop_back();
        path.pop_back();
    }
}

std::optional<std::vector<Direction>> scorer_sweep_sprint(Controller const& ct, int max_depth)
{
    std::vector<Direction> path;
    std::vector<Position> pearl_positions;
    std::vector<Position> visited{ct.get_position()};
    std::optional<std::vector<Direction>> best;
    int best_net = -1;
    explore_sweep(ct, ct.get_position(), path, 0, pearl_positions, visited, max_depth, best, best_net);
    return best;
}

struct AdjacentDragon {
    Direction direction;
    DragonPart part;
};

std::vector<AdjacentDragon> adjacent_enemy_heads(Controller const& ct)
{
    std::vector<AdjacentDragon> found;
    auto const* here = ct.get_tile(ct.get_position());
    if (!here) return found;
    for (auto direction : Direction::get_direction_list()) {
        if (!cardinal_open(*here, direction)) continue;
        auto const* tile = ct.get_tile(ct.get_position().add_dir(direction));
        if (!tile) continue;
        auto const* dragon = tile->get_dragon();
        if (dragon && dragon->is_head() && dragon->get_team() != ct.get_team()) found.push_back({direction, *dragon});
    }
    return found;
}

std::optional<Position> nearest_visible_enemy_head(Controller const& ct)
{
    std::optional<Position> best;
    int best_distance = std::numeric_limits<int>::max();
    for (auto const& tile : ct.get_tiles()) {
        auto const* dragon = tile.get_dragon();
        if (!dragon || !dragon->is_head() || dragon->get_team() == ct.get_team()) continue;
        int const distance = std::abs(tile.get_position().x - ct.get_position().x)
                            + std::abs(tile.get_position().y - ct.get_position().y);
        if (distance < best_distance) {
            best_distance = distance;
            best = tile.get_position();
        }
    }
    return best;
}

// A trade is guaranteed when the enemy head's ID is below ours: turn order
// is globally ascending by ID, so a lower-ID dragon has already taken its
// final position for this round by the time we act. A higher-ID head might
// still dodge, so that trade is opportunistic. The scorer never takes either
// kind -- head-to-head always kills both dragons regardless of length, and
// the scorer has nothing to gain and everything to lose from that trade.
bool worth_guaranteed_trade(Controller const& ct, Role role, DragonPart const& enemy)
{
    return role != Role::SCORER && enemy.get_id() < ct.get_id() && ct.get_unit_count() > 1;
}

bool worth_opportunistic_trade(Controller const& ct, Role role, DragonPart const& enemy)
{
    return (role == Role::HUNTER || role == Role::WORKER) && enemy.get_id() > ct.get_id() && ct.get_unit_count() > 2;
}

// ---- sonar: "I see a long enemy dragon" advisory relay ----------------
//
// Sonar has no sender/team identity and can hit either team, so the payload
// alone must be self-describing and harmless if forged: a rough compass
// direction and clamped distance, nothing that commits a receiver to
// anything -- it only ever biases a fallback choice, never overrides a
// currently-visible opportunity.

constexpr std::uint32_t ALERT_FLAG = 1u << 31;
constexpr int ALERT_LENGTH_THRESHOLD = 6;

std::uint32_t encode_alert(Direction direction, int distance)
{
    std::uint32_t dir_bits = 0;
    switch (direction.value) {
    case Direction::NORTH: dir_bits = 0; break;
    case Direction::EAST: dir_bits = 1; break;
    case Direction::SOUTH: dir_bits = 2; break;
    default: dir_bits = 3; break;
    }
    std::uint32_t const dist_bits = static_cast<std::uint32_t>(std::clamp(distance, 0, 255));
    return ALERT_FLAG | (dir_bits << 8U) | dist_bits;
}

struct DecodedAlert {
    Direction direction;
    int distance;
};

std::optional<DecodedAlert> decode_alert(std::uint32_t message)
{
    if ((message & ALERT_FLAG) == 0) return std::nullopt;
    std::uint32_t const dir_bits = (message >> 8U) & 0x3U;
    int const distance = static_cast<int>(message & 0xFFU);
    Direction const direction = dir_bits == 0 ? Direction::NORTH
                               : dir_bits == 1 ? Direction::EAST
                               : dir_bits == 2 ? Direction::SOUTH
                                               : Direction::WEST;
    return DecodedAlert{direction, distance};
}

int visible_enemy_length_lower_bound(Controller const& ct, int enemy_id)
{
    int count = 0;
    for (auto const& tile : ct.get_tiles()) {
        auto const* dragon = tile.get_dragon();
        if (dragon && dragon->get_id() == enemy_id) count++;
    }
    return count;
}

Direction dominant_direction(Position from, Position to)
{
    int const dx = to.x - from.x;
    int const dy = to.y - from.y;
    return std::abs(dx) >= std::abs(dy) ? (dx >= 0 ? Direction::EAST : Direction::WEST)
                                        : (dy >= 0 ? Direction::SOUTH : Direction::NORTH);
}

// Looks for an enemy long enough to be worth calling in on. Returns the
// freshly-encoded alert, or nullopt if nothing worth reporting is visible.
std::optional<std::uint32_t> spot_long_enemy(Controller const& ct)
{
    for (auto const& tile : ct.get_tiles()) {
        auto const* dragon = tile.get_dragon();
        if (!dragon || !dragon->is_head() || dragon->get_team() == ct.get_team()) continue;
        if (visible_enemy_length_lower_bound(ct, dragon->get_id()) < ALERT_LENGTH_THRESHOLD) continue;
        auto const direction = dominant_direction(ct.get_position(), tile.get_position());
        return encode_alert(direction, chebyshev(ct.get_position(), tile.get_position()));
    }
    return std::nullopt;
}

struct Action {
    enum class Kind { MOVE, SPRINT, SPLIT } kind;
    Direction direction{Direction::NORTH};
    std::vector<Direction> path;
    int split_size = 0;
};

Action choose_action(Controller const& ct, Game const& game, Role role, int split_length_threshold, int team_unit_count,
                      std::optional<Direction> incoming_alert_direction = std::nullopt)
{
    auto const length = ct.get_length();
    bool const seek_enemies = role == Role::HUNTER || role == Role::WORKER;

    // Elimination trades: free intel, no path search, always mutual-kill.
    // The scorer skips this block entirely -- see worth_guaranteed_trade.
    for (auto const& adjacent : adjacent_enemy_heads(ct)) {
        if (worth_guaranteed_trade(ct, role, adjacent.part) || worth_opportunistic_trade(ct, role, adjacent.part))
            return {Action::Kind::MOVE, adjacent.direction, {}, 0};
    }

    // Tactical sprint onto a slightly further head (hunters/workers/farmers
    // only -- the scorer's sprint budget is reserved for the pearl-sweep and
    // escape cases below).
    if (role != Role::SCORER) {
        if (auto const target = nearest_visible_enemy_head(ct)) {
            auto const* target_tile = ct.get_tile(*target);
            auto const* enemy = target_tile ? target_tile->get_dragon() : nullptr;
            if (enemy && (worth_guaranteed_trade(ct, role, *enemy) || worth_opportunistic_trade(ct, role, *enemy))) {
                if (auto path = bfs_path(ct, *target, 3); path && path->size() >= 2 && can_sprint(length, static_cast<int>(path->size())))
                    return {Action::Kind::SPRINT, Direction::NORTH, *path, 0};
            }
        }
    }

    // The scorer's one offensive-looking exception: a contested pearl sweep
    // that is net length-safe. See scorer_sweep_sprint for why an
    // uncontested sweep is deliberately excluded (it is strictly worse than
    // walking there turn by turn).
    if (role == Role::SCORER) {
        if (auto path = scorer_sweep_sprint(ct, 3); path && can_sprint(length, static_cast<int>(path->size())))
            return {Action::Kind::SPRINT, Direction::NORTH, *path, 0};
    }

    auto const alert_hint = role == Role::SCORER ? std::nullopt : incoming_alert_direction;
    auto const survey_result = survey(ct);
    int const area_threshold = std::min(length, 8);
    auto const* best = pick_best(survey_result.branches, seek_enemies, area_threshold, alert_hint);
    if (!best) best = pick_best(survey_result.branches, seek_enemies, 0, alert_hint);

    if (best) {
        bool split_now = false;
        int split_size = 0;
        if (role == Role::FARMER || role == Role::HUNTER) {
            split_size = 2;
            split_now = length >= 4 && ct.can_split(split_size);
        } else if (role == Role::WORKER) {
            split_size = 2;
            split_now = length >= 4 && team_unit_count < LENGTH_MODE_UNIT_CAP && ct.can_split(split_size);
        } else if (role == Role::SCORER && length >= split_length_threshold && ct.can_split(std::clamp(length / 3, 2, length - 2))) {
            // Unreachable in normal play (the scorer never splits by policy);
            // kept only so an emergency call site could still use it safely.
            split_size = std::clamp(length / 3, 2, length - 2);
            split_now = false;
        }
        if (split_now) return {Action::Kind::SPLIT, Direction::NORTH, {}, split_size};
        return {Action::Kind::MOVE, best->first, {}, 0};
    }

    // Trapped: no safe first step exists at all. Try a pocket-escape sprint
    // before resorting to a blind step -- this applies to every role,
    // including the scorer, since dying costs everything anyway.
    {
        std::vector<Position> candidates;
        for (auto const& tile : ct.get_tiles())
            if (!tile.get_dragon() && tile.get_position() != ct.get_position()) candidates.push_back(tile.get_position());

        auto const degree = [&](Position position) {
            auto const* tile = ct.get_tile(position);
            int open = 0;
            if (tile)
                for (auto direction : Direction::get_direction_list()) open += cardinal_open(*tile, direction) ? 1 : 0;
            return open;
        };
        auto const dist_to_us = [&](Position position) { return chebyshev(ct.get_position(), position); };
        std::sort(candidates.begin(), candidates.end(), [&](Position a, Position b) {
            return std::pair(degree(a), dist_to_us(a)) > std::pair(degree(b), dist_to_us(b));
        });

        int const max_depth = std::max(1, length - 1);
        for (auto const& candidate : candidates) {
            auto path = bfs_path(ct, candidate, max_depth);
            if (path && !path->empty() && can_sprint(length, static_cast<int>(path->size())))
                return {Action::Kind::SPRINT, Direction::NORTH, *path, 0};
        }
    }
    if (survey_result.unverified_portal) return {Action::Kind::MOVE, survey_result.unverified_portal->direction, {}, 0};
    if (survey_result.blind_edge) return {Action::Kind::MOVE, *survey_result.blind_edge, {}, 0};
    if (survey_result.body_blocked_edge) return {Action::Kind::MOVE, *survey_result.body_blocked_edge, {}, 0};
    return {Action::Kind::MOVE, ct.get_dir(), {}, 0};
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
    assert(bot::role_for(3, bot::Mode::ELIMINATION) == bot::Role::FARMER);
    assert(bot::role_for(4, bot::Mode::ELIMINATION) == bot::Role::HUNTER);
    assert(bot::role_for(0, bot::Mode::LENGTH) == bot::Role::SCORER);
    assert(bot::role_for(2, bot::Mode::LENGTH) == bot::Role::WORKER);

    auto const alert = bot::encode_alert(unswbc::Direction::EAST, 5);
    auto const decoded = bot::decode_alert(alert);
    assert(decoded && decoded->direction == unswbc::Direction::EAST && decoded->distance == 5);
    assert(!bot::decode_alert(0));

    unswbc::Game game(40, 40, 64);
    unswbc::game = &game;
    unswbc::Tile here({5, 5});
    unswbc::Tile north({5, 4});
    unswbc::Vision vision({here, north});
    unswbc::Controller controller(0, unswbc::Team::A, unswbc::Direction::NORTH, vision, 64);
    controller.head.position = {5, 5};
    assert(bot::cardinal_open(*controller.get_tile({5, 5}), unswbc::Direction::NORTH));
    controller.vision.get_tile({5, 5})->get_edge(unswbc::Direction::NORTH).edge_type = unswbc::EdgeType::KELP;
    assert(!bot::cardinal_open(*controller.get_tile({5, 5}), unswbc::Direction::NORTH));
    assert(bot::mode_for(game) == bot::Mode::LENGTH);
}
#else
int main()
{
    auto [ct, game] = unswbc::init();
    bool first_turn = true;
    bool emergency_split_available = false;
    // Grows after every elimination-mode split so a dragon does not split
    // every single turn once it regrows past the threshold.
    int split_length_threshold = 9;

    while (unswbc::update(ct, game)) {
        bot::learn_portal_landing(ct.get_position());
        bot::observe_portals(ct);
        if (first_turn) {
            emergency_split_available = game.get_round_num() == 1;
            first_turn = false;
        }

        auto const mode = bot::mode_for(game);
        auto const role = bot::role_for(ct.get_id(), mode);

        if (role == bot::Role::SCORER && game.get_round_num() % 40 == 0)
            ct.output_log("DIAG", "round", game.get_round_num(), "id", ct.get_id(), "len", ct.get_length(),
                           "units", ct.get_unit_count(), "mode", static_cast<int>(mode));

        std::optional<std::uint32_t> outgoing_alert = bot::spot_long_enemy(ct);
        std::optional<bot::Direction> incoming_alert_direction;
        for (auto message : ct.get_sonar_messages()) {
            if (auto decoded = bot::decode_alert(message)) {
                incoming_alert_direction = decoded->direction;
                if (!outgoing_alert && role != bot::Role::SCORER) outgoing_alert = message;
                break;
            }
        }

        auto const action = bot::choose_action(ct, game, role, split_length_threshold, ct.get_unit_count(), incoming_alert_direction);
        switch (action.kind) {
        case bot::Action::Kind::MOVE: {
            bool const trapped = !ct.get_tile(ct.get_position())
                                  || !bot::cardinal_open(*ct.get_tile(ct.get_position()), action.direction);
            if (trapped && emergency_split_available && ct.can_split(2)) {
                ct.do_split(2);
                emergency_split_available = false;
            } else {
                bot::note_if_crossing_portal(ct, ct.get_position(), action.direction);
                ct.make_move(action.direction);
            }
#ifdef BOT_DEBUG
            ct.set_indicator_string(trapped ? "trapped" : "move");
#endif
            break;
        }
        case bot::Action::Kind::SPRINT:
            ct.make_moves(action.path);
#ifdef BOT_DEBUG
            ct.set_indicator_string("sprint");
#endif
            break;
        case bot::Action::Kind::SPLIT:
            ct.do_split(action.split_size);
            split_length_threshold += 6;
#ifdef BOT_DEBUG
            ct.set_indicator_string("split");
#endif
            break;
        }
        if (outgoing_alert) ct.send_sonar(*outgoing_alert);
        unswbc::end_turn();
    }
}
#endif
