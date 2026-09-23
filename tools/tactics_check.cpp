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

    // A five-segment enemy can reach this scorer in four steps, not five.
    game.width = game.height = 32;
    ct.head.position = {5,5}; ct.head.dir = unswbc::Direction::NORTH; ct.length = 8;
    tiles.clear();
    for (int y = 2; y <= 8; ++y) for (int x = 2; x <= 8; ++x)
        tiles.emplace_back(unswbc::Position{x,y}, std::nullopt, -1);
    ct.vision = unswbc::Vision(tiles);
    ct.vision.get_tile({5,5})->dragon_part = ct.head;
    for (int y = 3; y <= 7; ++y)
        ct.vision.get_tile({8,y})->dragon_part = unswbc::DragonPart({8,y},21,
            unswbc::Team::B,unswbc::Direction::WEST,y==3);
    bot::sprint_threat.update(ct);
    assert(bot::sprint_threat.contains({5,4}));
    assert(!bot::sprint_threat.contains({4,4}));
    assert(!bot::traffic_safe_step(ct, unswbc::Direction::NORTH));
    auto dodge = bot::escape_sprint(ct);
    if (dodge) {
        auto p = ct.get_position();
        for (auto d : *dodge) p = p.add_dir(d);
        assert(!bot::sprint_threat.contains(p));
    }
    ct.vision.get_tile({8,3})->get_edge(unswbc::Direction::WEST).edge_type = unswbc::EdgeType::KELP;
    ct.vision.get_tile({8,3})->get_edge(unswbc::Direction::NORTH).edge_type = unswbc::EdgeType::KELP;
    bot::sprint_threat.update(ct);
    assert(!bot::sprint_threat.contains({5,3})); // Bodies/kelp block the attack.
    ct.length = 3;
    bot::sprint_threat.update(ct);
    assert(!bot::sprint_threat.contains({8,2})); // No stale threat across turns.

    ct.length = 8;
    ct.vision = unswbc::Vision(tiles);
    ct.vision.get_tile({5,5})->dragon_part = ct.head;
    ct.vision.get_tile({5,5})->get_edge(unswbc::Direction::WEST).edge_type = unswbc::EdgeType::KELP;
    std::array<unswbc::Position, 5> hunter_body{{{7,5}, {8,5}, {8,6}, {8,7}, {7,7}}};
    for (int i = 0; i < 5; ++i)
        ct.vision.get_tile(hunter_body[i])->dragon_part = unswbc::DragonPart(hunter_body[i],21,
            unswbc::Team::B,unswbc::Direction::WEST,i==0);
    bot::sprint_threat.update(ct);
    dodge = bot::escape_sprint(ct);
    assert(dodge && bot::can_sprint(ct.get_length(), dodge->size()));
    auto endpoint = ct.get_position();
    for (auto d : *dodge) endpoint = endpoint.add_dir(d);
    assert(!bot::sprint_threat.contains(endpoint));
}
