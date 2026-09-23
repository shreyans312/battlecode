#pragma once

namespace bot {
// Only permanent edge structure and a symmetry mask persist, not resources.
struct Symmetry {
    std::array<unsigned short, 64 * 64> structure{};
    unsigned possible = (1 << 1) | (1 << 2) | (1 << 3);

    static unswbc::Position mirror(unswbc::Position p, int axis) {
        auto [w, h] = unswbc::game->get_map_size();
        return {axis & 1 ? w - 1 - p.x : p.x, axis & 2 ? h - 1 - p.y : p.y};
    }
    static unsigned reflected(unsigned edges, int axis) {
        unsigned out = 0x100;
        for (int d = 0; d < 4; ++d) {
            int other = d;
            if ((axis & 1) && (d == 1 || d == 3)) other = 4 - d;
            if ((axis & 2) && (d == 0 || d == 2)) other = 2 - d;
            out |= ((edges >> (2 * d)) & 3) << (2 * other);
        }
        return out;
    }
    void update(unswbc::Controller const& ct) {
        auto dirs = unswbc::Direction::get_direction_list();
        for (auto const& tile : ct.get_tiles()) {
            unsigned edges = 0x100;
            for (int d = 0; d < 4; ++d)
                edges |= static_cast<unsigned>(tile.get_edge(dirs[d]).get_edge_type()) << (2 * d);
            structure[tile.position.y * 64 + tile.position.x] = edges;
        }
        for (auto const& tile : ct.get_tiles()) for (int axis = 1; axis <= 3; ++axis) {
            if (!(possible & (1 << axis))) continue;
            auto p = mirror(tile.position, axis);
            unsigned known = structure[p.y * 64 + p.x];
            unsigned own = structure[tile.position.y * 64 + tile.position.x];
            auto const* live = ct.get_tile(p);
            if ((known && known != reflected(own, axis))
                || (live && live->get_pearl_time() != tile.get_pearl_time()))
                possible &= ~(1 << axis);
        }
    }
    std::optional<unswbc::Position> target(unswbc::Controller const& ct) const {
        if (!possible || (possible & (possible - 1))) return std::nullopt;
        int axis = possible == (1 << 1) ? 1 : possible == (1 << 2) ? 2 : 3;
        std::optional<unswbc::Position> best;
        int soonest = 13;
        for (auto const& tile : ct.get_tiles()) {
            auto p = mirror(tile.position, axis);
            int distance = grid_distance(ct.get_position(), p), countdown = tile.get_pearl_time();
            // A synchronized spawn attempt, NOT evidence of a pearl or free exit.
            // ponytail: distance is a lower bound; replan after each fresh view.
            if (ct.get_tile(p) || distance > 8 || countdown < distance || countdown >= soonest) continue;
            best = p; soonest = countdown;
        }
        return best;
    }
};
} // namespace bot
