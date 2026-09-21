#include "helper.hpp"

#include <algorithm>
#include <array>
#include <limits>
#include <unordered_map>
#include <vector>

namespace {

int wrapped_distance(int a, int b, int size)
{
    int const direct = std::abs(a - b);
    return std::min(direct, size - direct);
}

int distance(unswbc::Position const a, unswbc::Position const b, unswbc::Game const& game)
{
    return wrapped_distance(a.x, b.x, game.width) + wrapped_distance(a.y, b.y, game.height);
}

bool safe_step(unswbc::Controller const& ct, unswbc::Direction const direction)
{
    if (direction == ct.get_dir().get_opposite())
        return false;

    auto const here = ct.get_position();
    auto const* tile = ct.get_tile(here);
    auto const* ahead = ct.get_tile(here.add_dir(direction));
    return tile && tile->get_edge(direction).is_passable() && ahead && !ahead->get_dragon();
}

bool has_safe_step(unswbc::Controller const& ct)
{
    auto const directions = unswbc::Direction::get_direction_list();
    return std::any_of(directions.begin(), directions.end(),
                       [&ct](auto const direction) { return safe_step(ct, direction); });
}

int free_space(unswbc::Controller const& ct, unswbc::Position const start)
{
    std::vector<unswbc::Position> open{start};
    std::vector<unswbc::Position> seen{start};

    for (std::size_t i = 0; i < open.size(); ++i) {
        auto const* tile = ct.get_tile(open[i]);
        if (!tile)
            continue;

        for (auto const direction : unswbc::Direction::get_direction_list()) {
            auto const next = open[i].add_dir(direction);
            auto const* next_tile = ct.get_tile(next);
            if (!next_tile || next_tile->get_dragon() || !tile->get_edge(direction).is_passable()
                || tile->get_edge(direction).is_portal()
                || std::find(seen.begin(), seen.end(), next) != seen.end())
                continue;
            seen.push_back(next);
            open.push_back(next);
        }
    }
    return static_cast<int>(seen.size());
}

int exits(unswbc::Controller const& ct, unswbc::Position const position)
{
    auto const* tile = ct.get_tile(position);
    if (!tile)
        return 0;

    int count = 0;
    for (auto const direction : unswbc::Direction::get_direction_list()) {
        auto const* next = ct.get_tile(position.add_dir(direction));
        count += next && !next->get_dragon() && tile->get_edge(direction).is_passable()
                 && !tile->get_edge(direction).is_portal();
    }
    return count;
}

int head_risk(unswbc::Controller const& ct, unswbc::Position const position,
              unswbc::Game const& game)
{
    return static_cast<int>(std::count_if(ct.get_tiles().begin(), ct.get_tiles().end(),
        [&](auto const& tile) {
            auto const* dragon = tile.get_dragon();
            return dragon && dragon->is_head() && dragon->get_id() != ct.get_id()
                   && distance(position, tile.get_position(), game) <= 1;
        }));
}

unswbc::Position choose_target(unswbc::Controller const& ct)
{
    auto target = ct.get_position();
    int best_pearl_distance = std::numeric_limits<int>::max();
    int best_countdown = std::numeric_limits<int>::max();

    for (auto const& tile : ct.get_tiles()) {
        int const d = distance(ct.get_position(), tile.get_position(), *unswbc::game);
        if (tile.has_pearl() && d < best_pearl_distance) {
            target = tile.get_position();
            best_pearl_distance = d;
        } else if (best_pearl_distance == std::numeric_limits<int>::max()
                   && tile.get_pearl_time() >= 0
                   && tile.get_pearl_time() < best_countdown) {
            target = tile.get_position();
            best_countdown = tile.get_pearl_time();
        }
    }
    return target;
}

unswbc::Direction choose_move(
    unswbc::Controller const& ct, unswbc::Game const& game,
    std::unordered_map<unswbc::Position, int, unswbc::PositionHash> const& visits,
    bool spread)
{
    auto const target = choose_target(ct);
    auto const facing = ct.get_dir();
    std::array const directions = !spread || ct.get_id() % 2
        ? std::array{facing, facing.get_left(), facing.get_right()}
        : std::array{facing, facing.get_right(), facing.get_left()};
    auto best = facing;
    std::array<int, 7> best_score{};
    bool found = false;

    for (auto const direction : directions) {
        if (!safe_step(ct, direction))
            continue;

        auto const* tile = ct.get_tile(ct.get_position());
        auto const next = ct.get_position().add_dir(direction);
        auto const* next_tile = ct.get_tile(next);
        auto const visited = visits.find(next);
        std::array const score{
            tile->get_edge(direction).is_portal() ? 0 : 1,
            -head_risk(ct, next, game),
            next_tile->has_pearl() ? 1 : 0,
            free_space(ct, next),
            exits(ct, next),
            visited == visits.end() ? 0 : -visited->second,
            -distance(next, target, game),
        };

        if (!found || score > best_score) {
            best = direction;
            best_score = score;
            found = true;
        }
    }
    return best;
}

} // namespace

int main()
{
    auto [ct, game] = unswbc::init();
    std::unordered_map<unswbc::Position, int, unswbc::PositionHash> visits;
    int const area = game.width * game.height;
    bool const aggressive = area == 256 && ct.get_length() != 3 && game.round_num < 50;

    while (unswbc::update(ct, game)) {
        visits[ct.get_position()]++;
        if (aggressive && ct.get_length() >= 4 && ct.can_split(2))
            ct.do_split(2);
        else if (!has_safe_step(ct) && ct.can_split(2))
            ct.do_split(2);
        else if (!aggressive && (ct.get_id() > 1 || ct.get_unit_count() == 1)
                 && ct.get_length() >= (area >= 900 && area <= 1500 ? 18 : 12)
                 && ct.get_unit_count() < std::min(24, std::max(8, area / 96))
                 && ct.can_split(2))
            ct.do_split(2);
        else
            ct.make_move(choose_move(ct, game, visits, aggressive));
        unswbc::end_turn();
    }
}
