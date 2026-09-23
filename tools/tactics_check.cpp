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

    // A food-rich straight lane: exact own-body reconstruction and collection.
    ct.length = 2;
    std::vector<unswbc::Tile> tiles;
    for (int y = 2; y <= 8; ++y) for (int x = 2; x <= 8; ++x)
        tiles.emplace_back(unswbc::Position{x,y}, std::nullopt, -1);
    ct.vision = unswbc::Vision(tiles);
    ct.vision.get_tile({5,5})->dragon_part = ct.head;
    ct.vision.get_tile({4,5})->dragon_part = unswbc::DragonPart({4,5},20,unswbc::Team::A,unswbc::Direction::EAST,false);
    ct.vision.get_tile({6,5})->pearl = true;
    ct.vision.get_tile({7,5})->pearl = true;
    assert(bot::temporal_harvest(ct) == unswbc::Direction::EAST);
    ct.vision.get_tile({6,5})->pearl = false;
    ct.vision.get_tile({7,5})->pearl = false;
    assert(!bot::temporal_harvest(ct));
    // Countdown one spawns NEXT turn: do not sit on and destroy the spawn now.
    ct.vision.get_tile({6,5})->pearl_time = 1;
    auto const timed = bot::temporal_harvest(ct);
    assert(timed && *timed != unswbc::Direction::EAST);

    // Replay 79064, round 38: two kelp edges, own neck, one allied head.
    // The doomed mover must not kill the otherwise surviving ally as well.
    ct.head.position = {10,2}; ct.head.dir = unswbc::Direction::EAST; ct.length = 3;
    auto here = unswbc::Tile({10,2},ct.head);
    here.get_edge(unswbc::Direction::NORTH).edge_type = unswbc::EdgeType::KELP;
    here.get_edge(unswbc::Direction::EAST).edge_type = unswbc::EdgeType::KELP;
    ct.vision = unswbc::Vision({here,unswbc::Tile({10,1}),unswbc::Tile({11,2}),
        unswbc::Tile({9,2},unswbc::DragonPart({9,2},20,unswbc::Team::A,unswbc::Direction::EAST,false)),
        unswbc::Tile({10,3},unswbc::DragonPart({10,3},10,unswbc::Team::A,unswbc::Direction::NORTH,true))});
    auto sacrifice = bot::safety_filter(ct,unswbc::Direction::SOUTH);
    assert(sacrifice == unswbc::Direction::NORTH || sacrifice == unswbc::Direction::EAST);

    // A three-step kill is affordable only because the first step eats a pearl.
    game.width = game.height = 12;
    ct.head.position = {5,5}; ct.head.dir = unswbc::Direction::EAST;
    ct.head.dragon_id = 20; ct.length = 3; ct.unit_count = 3;
    tiles.clear();
    for (int y = 2; y <= 8; ++y) for (int x = 2; x <= 8; ++x)
        tiles.emplace_back(unswbc::Position{x,y}, std::nullopt, -1);
    ct.vision = unswbc::Vision(tiles);
    ct.vision.get_tile({5,5})->dragon_part = ct.head;
    ct.vision.get_tile({8,5})->dragon_part = unswbc::DragonPart(
        {8,5},21,unswbc::Team::B,unswbc::Direction::WEST,true);
    ct.vision.get_tile({8,6})->dragon_part = unswbc::DragonPart(
        {8,6},21,unswbc::Team::B,unswbc::Direction::NORTH,false);
    ct.vision.get_tile({8,4})->dragon_part = unswbc::DragonPart(
        {8,4},30,unswbc::Team::A,unswbc::Direction::SOUTH,true);
    assert(!bot::calculated_sprint(ct, game));
    ct.vision.get_tile({6,5})->pearl = true;
    auto funded = bot::calculated_sprint(ct, game);
    assert(funded && funded->size() == 3);

    // Lower IDs already acted, so they do not receive same-round support credit.
    ct.vision.get_tile({8,4})->dragon_part->dragon_id = 10;
    assert(!bot::calculated_sprint(ct, game));
    ct.vision.get_tile({8,4})->dragon_part->dragon_id = 30;
    ct.vision.get_tile({7,5})->dragon_part = unswbc::DragonPart(
        {7,5},10,unswbc::Team::B,unswbc::Direction::WEST,false);
    assert(!bot::calculated_sprint(ct, game)); // A lower-ID body is a wall.
    ct.vision.get_tile({7,5})->dragon_part.reset();
    ct.vision.get_tile({8,5})->dragon_part->dragon_id = 10;
    ct.vision.get_tile({8,6})->dragon_part->dragon_id = 10;
    assert(bot::calculated_sprint(ct, game)); // Its head remains a valid terminal target.

    // Static A* remembers a detour; current lower-ID bodies still block it.
    ct.head.position = {5,5}; ct.head.dir = unswbc::Direction::NORTH;
    tiles.clear();
    for (int y = 2; y <= 8; ++y) for (int x = 2; x <= 8; ++x)
        tiles.emplace_back(unswbc::Position{x,y}, std::nullopt, -1);
    ct.vision = unswbc::Vision(tiles);
    ct.vision.get_tile({5,5})->dragon_part = ct.head;
    ct.vision.get_tile({5,5})->get_edge(unswbc::Direction::NORTH).edge_type = unswbc::EdgeType::KELP;
    ct.vision.get_tile({5,5})->get_edge(unswbc::Direction::WEST).edge_type = unswbc::EdgeType::KELP;
    bot::Exploration memory;
    memory.update(ct, 1, false);
    memory.goal = unswbc::Position{5,3};
    assert(memory.route(ct) == unswbc::Direction::EAST);
    ct.vision.get_tile({6,5})->dragon_part = unswbc::DragonPart(
        {6,5},10,unswbc::Team::A,unswbc::Direction::NORTH,false);
    memory.goal = unswbc::Position{5,3};
    assert(!memory.route(ct));
}
