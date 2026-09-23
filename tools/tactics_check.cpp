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

    // Unknown-map portal access: spare short workers scout, scorers do not.
    ct.head.position = {5,5}; ct.head.dir = unswbc::Direction::EAST;
    ct.head.dragon_id = 16;
    ct.length = 3; ct.unit_count = 4;
    ct.vision = unswbc::Vision({unswbc::Tile({5,5}, ct.head)});
    ct.vision.get_tile({5,5})->get_edge(unswbc::Direction::NORTH) =
        unswbc::Edge(true, unswbc::EdgeType::PORTAL, 7);
    auto portal = [&](int round, int last, bool scorer = false) {
        return bot::portal_scout(ct, round, last, 0, scorer, true);
    };
    assert(portal(100, 0));
    assert(!portal(100, 90));
    assert(!portal(400, 0));
    assert(!portal(100, 0, true));
    ct.unit_count = 1; assert(!portal(100, 0));
    ct.unit_count = 4; ct.length = 4; assert(!portal(100, 0));
    ct.length = 3; ct.head.dir = unswbc::Direction::SOUTH;
    bool routing = false;
    harvest.choose(ct, 100, unswbc::Direction::SOUTH, true, &routing);
    assert(!routing); // A portal behind the neck is not a legal shortcut.
    ct.head.dir = unswbc::Direction::EAST;
    assert(harvest.choose(ct, 100, unswbc::Direction::EAST, true, &routing) == unswbc::Direction::NORTH);
    assert(routing);
    assert(!bot::portal_scout(ct, 100, 0, 2, false, true));
    assert(!bot::portal_scout(ct, 100, 0, 0, false, false));
    ct.vision.get_tile({5,5})->pearl = true;
    assert(!portal(100, 0));
}
