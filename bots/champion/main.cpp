#include "helper.hpp"

#include <algorithm>
#include <array>
#include <cassert>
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

// Roughly one dragon in three camps countdown cells; the rest hunt for
// elimination trades. Deterministic from ID alone since split children start
// with no parent memory.
constexpr int FARMER_MODULUS = 3;

enum class Role { HUNTER, FARMER };

constexpr Role role_for(int dragon_id)
{
    return dragon_id % FARMER_MODULUS == 0 ? Role::FARMER : Role::HUNTER;
}

std::array<Direction, 4> directions(Direction facing)
{
    return {facing, facing.get_left(), facing.get_right(), facing.get_opposite()};
}

// ---- portal memory --------------------------------------------------------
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

// ---- local BFS pathfinding with pocket avoidance and portal reuse --------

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
    bool verified = false; // a currently-visible, currently-unoccupied tile
};

struct SurveyResult {
    std::vector<Branch> branches;
    std::optional<Fallback> unverified_portal; // known landing, but not currently visible
    std::optional<Direction> blind_edge;       // an unexplored portal with no landing memory at all
    std::optional<Direction> body_blocked_edge; // open, non-portal edge, but a body already occupies it
};

bool cardinal_open(Tile const& tile, Direction direction)
{
    return tile.get_edge(direction).is_passable() && !tile.get_edge(direction).is_portal();
}

// Explores every currently-visible tile reachable from the head without
// crossing kelp, without stepping on any dragon body, and without crossing an
// unverified portal. Known-safe portals (landing currently visible and
// unoccupied) are folded into the same search as a teleporting edge.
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

Branch const* pick_best(std::vector<Branch> const& branches, Role role, bool require_unit_advantage, int area_threshold)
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

    if (role == Role::HUNTER && require_unit_advantage) {
        consider([](Branch const& a, Branch const& b) {
            bool const a_has = a.enemy_head_distance != std::numeric_limits<int>::max();
            bool const b_has = b.enemy_head_distance != std::numeric_limits<int>::max();
            return a_has && (!b_has || a.enemy_head_distance < b.enemy_head_distance);
        });
        if (best && best->enemy_head_distance != std::numeric_limits<int>::max()) return best;
    }

    consider([](Branch const& a, Branch const& b) {
        return std::pair(a.best_countdown, a.countdown_distance) < std::pair(b.best_countdown, b.countdown_distance);
    });
    return best;
}

// ---- short lookahead path search, used only for rare tactical sprints ----
//
// Depth-limited BFS that records the full step sequence, used to line up a
// multi-step sprint onto either an enemy head (elimination trade) or an open
// tile (pocket escape). Intermediate tiles must be empty; only the final tile
// may hold the attack target.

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

struct Action {
    enum class Kind { MOVE, SPRINT, SPLIT } kind;
    Direction direction{Direction::NORTH};
    std::vector<Direction> path;
    int split_size = 0;
};

// A trade is guaranteed when the enemy head's ID is below ours: turn order is
// globally ascending by ID, so a lower-ID dragon has already taken its final
// position for this round by the time we act. A higher-ID head might still
// dodge, so that trade is opportunistic and reserved for hunters with a
// bigger unit cushion.
bool worth_guaranteed_trade(Controller const& ct, DragonPart const& enemy)
{
    return enemy.get_id() < ct.get_id() && ct.get_unit_count() > 1;
}

bool worth_opportunistic_trade(Controller const& ct, Role role, DragonPart const& enemy)
{
    return role == Role::HUNTER && enemy.get_id() > ct.get_id() && ct.get_unit_count() > 2;
}

Action choose_action(Controller const& ct, int split_length_threshold)
{
    auto const role = role_for(ct.get_id());
    auto const length = ct.get_length();

    // Elimination is the primary win condition we are optimizing for: an
    // immediately adjacent trade is free intel, needs no path search, and
    // always kills both dragons regardless of length.
    for (auto const& adjacent : adjacent_enemy_heads(ct)) {
        if (worth_guaranteed_trade(ct, adjacent.part) || worth_opportunistic_trade(ct, role, adjacent.part))
            return {Action::Kind::MOVE, adjacent.direction, {}, 0};
    }

    // Tactical sprint onto a slightly further head. This only fires when the
    // exact geometry lines up (a clear 2-3 step path to a real target), which
    // is what keeps sprinting rare instead of routine.
    if (auto const target = nearest_visible_enemy_head(ct)) {
        auto const* target_tile = ct.get_tile(*target);
        auto const* enemy = target_tile ? target_tile->get_dragon() : nullptr;
        if (enemy && (worth_guaranteed_trade(ct, *enemy) || worth_opportunistic_trade(ct, role, *enemy))) {
            if (auto path = bfs_path(ct, *target, 3); path && path->size() >= 2 && can_sprint(length, static_cast<int>(path->size())))
                return {Action::Kind::SPRINT, Direction::NORTH, *path, 0};
        }
    }

    auto const survey_result = survey(ct);
    int const area_threshold = std::min(length, 8);
    auto const* best = pick_best(survey_result.branches, role, ct.get_unit_count() > 1, area_threshold);
    if (!best) best = pick_best(survey_result.branches, role, ct.get_unit_count() > 1, 0);

    if (best) {
        // Growing the number of living snakes matters as much as any single
        // move: only take it when the step we'd otherwise make is safe, so a
        // split never substitutes for an escape.
        if (length >= split_length_threshold && ct.can_split(std::clamp(length / 3, 2, length - 2)))
            return {Action::Kind::SPLIT, Direction::NORTH, {}, std::clamp(length / 3, 2, length - 2)};
        return {Action::Kind::MOVE, best->first, {}, 0};
    }

    // Trapped: no safe first step exists at all. Try a pocket-escape sprint
    // before resorting to a blind step, spending the rare sprint budget on
    // survival instead of speed.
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
        auto const chebyshev = [&](Position position) {
            return std::max(std::abs(position.x - ct.get_position().x), std::abs(position.y - ct.get_position().y));
        };
        std::sort(candidates.begin(), candidates.end(), [&](Position a, Position b) {
            return std::pair(degree(a), chebyshev(a)) > std::pair(degree(b), chebyshev(b));
        });

        int const max_depth = std::max(1, length - 1);
        for (auto const& candidate : candidates) {
            auto path = bfs_path(ct, candidate, max_depth);
            if (path && !path->empty() && can_sprint(length, static_cast<int>(path->size()))) {
                return {Action::Kind::SPRINT, Direction::NORTH, *path, 0};
            }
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
    static_assert(bot::role_for(3) == bot::Role::FARMER);
    static_assert(bot::role_for(4) == bot::Role::HUNTER);

    unswbc::Game game(10, 10, 64);
    unswbc::game = &game;
    unswbc::Tile here({5, 5});
    unswbc::Tile north({5, 4});
    unswbc::Vision vision({here, north});
    unswbc::Controller controller(0, unswbc::Team::A, unswbc::Direction::NORTH, vision, 64);
    controller.head.position = {5, 5};
    assert(bot::cardinal_open(*controller.get_tile({5, 5}), unswbc::Direction::NORTH));
    controller.vision.get_tile({5, 5})->get_edge(unswbc::Direction::NORTH).edge_type = unswbc::EdgeType::KELP;
    assert(!bot::cardinal_open(*controller.get_tile({5, 5}), unswbc::Direction::NORTH));
}
#else
int main()
{
    auto [ct, game] = unswbc::init();
    bool first_turn = true;
    bool emergency_split_available = false;
    // Grows after every split so a dragon does not split every single turn
    // once it regrows past the threshold.
    int split_length_threshold = 9;

    while (unswbc::update(ct, game)) {
        bot::learn_portal_landing(ct.get_position());
        if (first_turn) {
            emergency_split_available = game.get_round_num() == 1;
            first_turn = false;
        }

        auto const action = bot::choose_action(ct, split_length_threshold);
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
        unswbc::end_turn();
    }
}
#endif
