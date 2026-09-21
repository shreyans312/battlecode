#include "helper.hpp"
#include "model.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <limits>
#include <vector>

namespace bot {

using unswbc::Controller;
using unswbc::Direction;
using unswbc::Position;

constexpr int INPUTS = 497;
constexpr int HIDDEN = 32;
constexpr int ACTIONS = 8;

std::array<Direction, 4> relative(Direction facing)
{
    return {facing, facing.get_left(), facing.get_right(), facing.get_opposite()};
}

bool clear(Controller const& ct, Position position, Direction direction)
{
    auto const* tile = ct.get_tile(position);
    if (!tile || !tile->get_edge(direction).is_passable()) return false;
    if (tile->get_edge(direction).is_portal()) return true;
    auto const* next = ct.get_tile(position.add_dir(direction));
    return next && !next->get_dragon();
}

std::array<bool, ACTIONS> mask(Controller const& ct)
{
    auto const dirs = relative(ct.get_dir());
    std::array<bool, ACTIONS> result{};
    for (int i = 0; i < 4; ++i) result[i] = clear(ct, ct.get_position(), dirs[i]);
    result[4] = ct.can_split(2);
    auto const* origin = ct.get_tile(ct.get_position());
    if (ct.get_length() > 2 && result[0] && origin && !origin->get_edge(dirs[0]).is_portal()) {
        auto const after_first = ct.get_position().add_dir(dirs[0]);
        result[5] = clear(ct, after_first, dirs[0]);
        result[6] = clear(ct, after_first, dirs[1]);
        result[7] = clear(ct, after_first, dirs[2]);
    }
    if (std::none_of(result.begin(), result.end(), [](bool value) { return value; })) result[0] = true;
    return result;
}

std::array<float, INPUTS> features(Controller const& ct, unswbc::Game const& game)
{
    std::array<float, INPUTS> out{};
    int index = 0;
    auto const directions = Direction::get_direction_list();
    for (auto const& tile : ct.get_tiles()) {
        auto const* body = tile.get_dragon();
        bool const friendly = body && body->get_team() == ct.get_team();
        bool const enemy = body && body->get_team() != ct.get_team();
        int const countdown = tile.get_pearl_time();
        out[index++] = tile.has_pearl();
        out[index++] = countdown < 0 ? 0.0f : 1.0f / (countdown + 1);
        out[index++] = friendly && !body->is_head();
        out[index++] = friendly && body->is_head();
        out[index++] = enemy && !body->is_head();
        out[index++] = enemy && body->is_head();
        for (auto direction : directions) {
            auto const& edge = tile.get_edge(direction);
            out[index++] = !edge.is_passable() ? 1.0f : edge.is_portal() ? -1.0f : 0.0f;
        }
    }
    for (auto direction : directions) out[index++] = ct.get_dir() == direction;
    out[index++] = std::min(ct.get_length(), 64) / 64.0f;
    out[index++] = ct.get_unit_count() / 64.0f;
    out[index++] = game.get_round_num() / 500.0f;
    assert(index == INPUTS);
    return out;
}

int choose(Controller const& ct, unswbc::Game const& game)
{
    auto const input = features(ct, game);
    std::array<float, HIDDEN> hidden{};
    for (int h = 0; h < HIDDEN; ++h) {
        float value = model::B0[h];
        for (int i = 0; i < INPUTS; ++i) value += model::W0[h * INPUTS + i] * input[i];
        hidden[h] = std::max(0.0f, value);
    }
    auto const legal = mask(ct);
    int best = 0;
    float best_value = -std::numeric_limits<float>::infinity();
    for (int action = 0; action < ACTIONS; ++action) {
        if (!legal[action]) continue;
        float value = model::B1[action];
        for (int h = 0; h < HIDDEN; ++h) value += model::W1[action * HIDDEN + h] * hidden[h];
        if (value > best_value) best_value = value, best = action;
    }
    return best;
}

void act(Controller& ct, int action)
{
    auto const dirs = relative(ct.get_dir());
    if (action < 4) ct.make_move(dirs[action]);
    else if (action == 4) ct.do_split(2);
    else if (action == 5) ct.make_moves({dirs[0], dirs[0]});
    else if (action == 6) ct.make_moves({dirs[0], dirs[1]});
    else ct.make_moves({dirs[0], dirs[2]});
}

} // namespace bot

#ifdef STRATEGY_SELF_TEST
int main()
{
    static_assert(model::W0.size() == bot::INPUTS * bot::HIDDEN);
    static_assert(model::W1.size() == bot::HIDDEN * bot::ACTIONS);
}
#else
int main()
{
    auto [ct, game] = unswbc::init();
    while (unswbc::update(ct, game)) {
        int const action = bot::choose(ct, game);
        bot::act(ct, action);
        ct.set_indicator_string("RL:" + std::to_string(action));
        unswbc::end_turn();
    }
}
#endif
