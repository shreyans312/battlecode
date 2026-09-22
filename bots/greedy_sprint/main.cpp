// Reuse the accepted movement, traffic, map-target, and split implementation.
#define main accepted_baseline_main
#include "../candidate/main.cpp"
#undef main

namespace greedy {

struct Path {
    std::vector<unswbc::Direction> steps;
    int pearls = 0;
};

template <typename Goal>
std::optional<Path> visible_path(unswbc::Controller const& ct, Goal goal, int max_depth)
{
    struct Node {
        unswbc::Position position;
        unswbc::Direction facing;
        std::vector<unswbc::Direction> steps;
        int pearls;
    };

    std::queue<Node> queue;
    std::unordered_set<unswbc::Position, unswbc::PositionHash> seen{ct.get_position()};
    queue.push({ct.get_position(), ct.get_dir(), {}, 0});

    while (!queue.empty()) {
        auto current = std::move(queue.front());
        queue.pop();
        if (static_cast<int>(current.steps.size()) >= max_depth) continue;

        for (auto direction : bot::directions(current.facing)) {
            if (direction == current.facing.get_opposite()) continue;
            auto const* tile = ct.get_tile(current.position);
            if (!tile || !tile->get_edge(direction).is_passable() || tile->get_edge(direction).is_portal()) continue;
            auto const next = current.position.add_dir(direction);
            auto const* next_tile = ct.get_tile(next);
            bool const is_goal = goal(next);
            if (!next_tile || (!is_goal && next_tile->get_dragon()) || !seen.insert(next).second) continue;

            auto steps = current.steps;
            steps.push_back(direction);
            int const pearls = current.pearls + next_tile->has_pearl();
            if (is_goal) return Path{std::move(steps), pearls};
            queue.push({next, direction, std::move(steps), pearls});
        }
    }
    return std::nullopt;
}

std::optional<Path> pearl_sprint(unswbc::Controller const& ct)
{
    auto path = visible_path(ct, [&](unswbc::Position position) {
        auto const* tile = ct.get_tile(position);
        return tile && tile->has_pearl();
    }, std::min(6, ct.get_length() - 1));
    if (!path || path->steps.size() < 2) return std::nullopt;
    if (static_cast<int>(path->steps.size()) > path->pearls) return std::nullopt;
    auto landing = ct.get_position();
    for (auto direction : path->steps) landing = landing.add_dir(direction);
    if (bot::safe_exits(ct, landing, path->steps.back()) < 2) return std::nullopt;
    return path;
}

constexpr bool keeps_length(int length, int steps, int pearls)
{
    return steps >= 2 && steps < length && steps - 1 <= pearls;
}

} // namespace greedy

#ifdef STRATEGY_SELF_TEST
int main()
{
    static_assert(greedy::keeps_length(4, 2, 1));
    static_assert(greedy::keeps_length(5, 3, 2));
    static_assert(!greedy::keeps_length(4, 3, 1));
    static_assert(!greedy::keeps_length(3, 3, 3));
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
        bool const safe = std::any_of(ordered.begin(), ordered.end(),
            [&ct](auto direction) { return bot::traffic_safe_step(ct, direction); });
        int const largest_child = ct.get_length() - 2;
        auto const sprint = safe && !attack && !trap ? greedy::pearl_sprint(ct) : std::nullopt;

        if (!safe && bot::can_split(ct.get_length(), largest_child,
                                    ct.get_unit_count(), game.get_unit_limit())) {
            ct.do_split(largest_child);
        } else if (attack) {
            ct.make_move(*attack);
        } else if (trap) {
            ct.make_move(*trap);
        } else if (sprint) {
            ct.make_moves(sprint->steps);
        } else if (!scorer && ct.can_split(2)) {
            ct.do_split(2);
        } else {
            auto const portal = scout.choose(ct, game, bot::portal_roll(ct.get_id(), game.get_round_num()));
            if (portal) {
                ct.make_move(*portal);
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
        }
        unswbc::end_turn();
    }
    return 0;
}
#endif
