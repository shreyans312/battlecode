#define STRATEGY_SELF_TEST
#define main baseline_checks
#include "../bots/top_clone/main.cpp"
#undef main
#include <fstream>

int main(int argc, char** argv) {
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

    game.width = game.height = 10;
    bot::Symmetry symmetry;
    ct.head.position = {1,2};
    ct.vision = unswbc::Vision({unswbc::Tile({1,2}), unswbc::Tile({8,2}),
        unswbc::Tile({1,7}), unswbc::Tile({8,7})});
    for (auto p : {unswbc::Position{1,2}, unswbc::Position{8,2}})
        ct.vision.get_tile(p)->get_edge(unswbc::Direction::NORTH).edge_type = unswbc::EdgeType::KELP;
    symmetry.update(ct);
    assert(symmetry.possible == (1 << 1)); // Edge evidence rules out y and xy.
    ct.vision.get_tile({8,2})->pearl = true;
    symmetry.update(ct);
    assert(symmetry.possible == (1 << 1)); // Occupancy/pearls are not symmetric.
    assert(!symmetry.target(ct)); // Zero countdown cannot promise a future pearl.
    for (int axis = 1; axis <= 3; ++axis) {
        auto p = unswbc::Position{0,9};
        assert(bot::Symmetry::mirror(bot::Symmetry::mirror(p, axis), axis) == p);
        assert(bot::Symmetry::reflected(bot::Symmetry::reflected(0x136, axis), axis) == 0x136);
    }
    ct.vision = unswbc::Vision({unswbc::Tile({1,2}, std::nullopt, 5)});
    assert(symmetry.target(ct) == unswbc::Position(8,2));
    ct.vision.get_tile({1,2})->pearl_time = -1;
    assert(!symmetry.target(ct));

    // Optional official-map audit: all static evidence must retain its real axis.
    for (int arg = 1; arg < argc; ++arg) {
        std::ifstream input(argv[arg]);
        assert(input);
        std::vector<unswbc::Tile> board;
        std::string line, label, axis;
        while (std::getline(input, line)) {
            std::istringstream fields(line);
            fields >> label;
            if (label == "MAP") {
                fields >> game.width >> game.height;
                for (int y = 0; y < game.height; ++y) for (int x = 0; x < game.width; ++x)
                    board.emplace_back(unswbc::Position{x,y});
            } else if (label == "SYMMETRY") fields >> axis;
            else if (label == "EDGE") {
                int id, type, portal; fields >> id >> type >> portal;
                int row = id / (game.width + 1), x = id % (game.width + 1);
                assert(x < game.width && row < 2 * game.height);
                unswbc::Position p{x,row/2};
                unswbc::Direction d = row % 2 ? unswbc::Direction::WEST : unswbc::Direction::NORTH;
                auto q = p.add_dir(d);
                unswbc::Edge edge(row % 2 == 0, static_cast<unswbc::EdgeType>(type), portal);
                board[p.y * game.width + p.x].get_edge(d) = edge;
                board[q.y * game.width + q.x].get_edge(d.get_opposite()) = edge;
            }
        }
        ct.vision = unswbc::Vision(board);
        bot::Symmetry audit;
        audit.update(ct);
        int expected = axis == "y" ? 1 : axis == "x" ? 2 : 3;
        assert(audit.possible & (1 << expected));
        std::cout << argv[arg] << " symmetry mask=" << audit.possible << '\n';
    }
}
