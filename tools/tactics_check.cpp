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
