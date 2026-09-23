#define STRATEGY_SELF_TEST
#define main baseline_checks
#include "../bots/top_clone/main.cpp"
#undef main

int main() {
    baseline_checks();
    unswbc::Game game(32, 32, 64);
    unswbc::game = &game;
    unswbc::Controller ct(20, unswbc::Team::A, unswbc::Direction::EAST, {}, 64);
    ct.head.position = {5, 5}; ct.length = 3; ct.unit_count = 5;
    std::vector<unswbc::Tile> tiles{unswbc::Tile({5, 5}, ct.head), unswbc::Tile({6, 5})};
    std::vector<unswbc::Position> enemy{{7,5}, {7,4}, {7,3}, {8,3}, {8,4}, {8,5}};
    for (auto p : enemy) tiles.emplace_back(p, unswbc::DragonPart(p, 21, unswbc::Team::B,
        unswbc::Direction::SOUTH, p == enemy.front()));
    ct.vision = unswbc::Vision(tiles);
    auto attack = bot::head_hunt(ct, false);
    assert(attack && attack->size() == 2);
    assert(!bot::head_hunt(ct, true));
    ct.length = 2;
    assert(!bot::head_hunt(ct, false)); // A second step cannot be paid.
    ct.vision.get_tile({6, 5})->pearl = true;
    assert(bot::head_hunt(ct, false)); // First-step pearl funds the next step.
    ct.vision.get_tile({5, 5})->get_edge(unswbc::Direction::EAST).edge_type = unswbc::EdgeType::PORTAL;
    assert(!bot::head_hunt(ct, false)); // Adjacent square is not a portal exit.

    ct.length = 5;
    ct.vision = unswbc::Vision({unswbc::Tile({5, 5}, ct.head), unswbc::Tile({6, 5}),
        unswbc::Tile({7, 5}), unswbc::Tile({8, 5}), unswbc::Tile({8, 6}),
        unswbc::Tile({6, 4}, unswbc::DragonPart({6, 4}, 21, unswbc::Team::B, unswbc::Direction::SOUTH, true))});
    auto escape = bot::escape_sprint(ct);
    assert(escape && escape->size() == 3);
    static bot::HarvestKernel harvest;
    ct.vision.get_tile({6, 4})->dragon_part.reset();
    ct.vision.get_tile({6, 5})->pearl = true;
    assert(harvest.choose(ct, 0, unswbc::Direction::NORTH) == unswbc::Direction::EAST);
}
