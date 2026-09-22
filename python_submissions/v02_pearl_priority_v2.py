"""Python port of Battlecode submission v2: pearl-priority-v2.

This is a behaviour-preserving translation of the downloaded C++ main.cpp.
It expects the official Python starter's helper.py beside it when run.
"""

# Import the official engine protocol and data model.
import helper as unswbc
# Import compass directions used by all movement decisions.
from helper import Direction
# Use a queue for breadth-first searches through visible tiles.
from collections import deque

# The engine controller is initialised in main().
ct: unswbc.Controller
# The shared game state is initialised in main().
game: unswbc.Game


# Return the shortest wrapped distance along one board axis.
def wrapped_distance(a, b, size):
    # Measure the direct separation first.
    direct = abs(a - b)
    # Wrapping around an edge may be shorter than travelling directly.
    return min(direct, size - direct)


# Return wrapped Manhattan distance between two tiles.
def distance(a, b):
    # Add the independently wrapped horizontal and vertical distances.
    return wrapped_distance(a.x, b.x, game.width) + wrapped_distance(a.y, b.y, game.height)


# Decide whether one ordinary step is visible, passable, and unoccupied.
def safe_step(direction):
    # Never reverse into this dragon's own body.
    if direction == ct.get_dir().get_opposite():
        # Reject the unsafe reversal.
        return False
    # Read the tile under the head.
    here = ct.get_position()
    # Read its edge information.
    tile = ct.get_tile(here)
    # Read the destination tile inside current vision.
    ahead = ct.get_tile(here.add_dir(direction))
    # A legal step needs a passable edge and an empty visible destination.
    return bool(tile and tile.get_edge(direction).is_passable() and ahead and not ahead.get_dragon())


# Check whether any non-reversing move can avoid an immediate collision.
def has_safe_step():
    # Test all four compass directions.
    return any(safe_step(direction) for direction in Direction.get_direction_list())


# Flood-fill the visible empty component reached by one candidate tile.
def free_space(start):
    # Start the breadth-first search at the proposed destination.
    queue = deque([start])
    # Remember visited positions so loops are processed once.
    seen = {start}
    # Explore until no reachable visible tile remains.
    while queue:
        # Take the oldest frontier position.
        position = queue.popleft()
        # Fetch its visible tile data.
        tile = ct.get_tile(position)
        # Unknown positions cannot be expanded safely.
        if tile is None:
            # Skip this frontier entry.
            continue
        # Try every cardinal edge from this tile.
        for direction in Direction.get_direction_list():
            # Calculate the wrapped neighbour coordinate.
            nxt = position.add_dir(direction)
            # Fetch the neighbour if it is visible.
            nxt_tile = ct.get_tile(nxt)
            # Exclude unknown, occupied, blocked, portal, and repeated tiles.
            if (nxt_tile is None or nxt_tile.get_dragon() or
                    not tile.get_edge(direction).is_passable() or
                    tile.get_edge(direction).is_portal() or nxt in seen):
                # Ignore unsafe branches.
                continue
            # Mark the neighbour as explored.
            seen.add(nxt)
            # Visit it later in breadth-first order.
            queue.append(nxt)
    # Larger components are safer than small pockets.
    return len(seen)


# Count safe non-portal exits from a visible position.
def exits(position):
    # Fetch the position's tile data.
    tile = ct.get_tile(position)
    # An unseen position has no verified exits.
    if tile is None:
        # Report zero verified exits.
        return 0
    # Start the exit count at zero.
    count = 0
    # Inspect each cardinal edge.
    for direction in Direction.get_direction_list():
        # Fetch the adjacent tile.
        nxt = ct.get_tile(position.add_dir(direction))
        # Count only visible empty destinations over ordinary passable edges.
        count += bool(nxt and not nxt.get_dragon() and
                      tile.get_edge(direction).is_passable() and
                      not tile.get_edge(direction).is_portal())
    # Return the number of verified ways out.
    return count


# Count enemy heads that could contest a proposed destination immediately.
def head_risk(position):
    # Scan visible tiles for nearby hostile heads.
    return sum(bool((dragon := tile.get_dragon()) and dragon.is_head() and
                    dragon.get_id() != ct.get_id() and
                    distance(position, tile.get_position()) <= 1)
               for tile in ct.get_tiles())



# Choose the nearest visible pearl, otherwise the soonest pearl countdown.
def choose_target():
    # Staying put is the fallback when no resource signal is visible.
    target = ct.get_position()
    # Infinity means no live pearl has been found yet.
    best_pearl_distance = float("inf")
    # Infinity means no countdown has been found yet.
    best_countdown = float("inf")
    # Inspect every tile in the 7x7 vision window.
    for tile in ct.get_tiles():
        # Measure wrapped distance from the head.
        tile_distance = distance(ct.get_position(), tile.get_position())
        # Prefer the closest pearl that exists now.
        if tile.has_pearl() and tile_distance < best_pearl_distance:
            # Remember this pearl's position.
            target = tile.get_position()
            # Tighten the best known pearl distance.
            best_pearl_distance = tile_distance
        # Only use countdowns when no live pearl is visible.
        elif (best_pearl_distance == float("inf") and tile.get_pearl_time() >= 0 and
              tile.get_pearl_time() < best_countdown):
            # Remember the earliest future spawn.
            target = tile.get_position()
            # Tighten the countdown threshold.
            best_countdown = tile.get_pearl_time()
    # Return the selected resource target.
    return target


# Score the three legal non-reversing moves lexicographically.
def choose_move(visits):
    # Find the current resource target.
    target = choose_target()
    # Preserve forward motion before considering turns.
    facing = ct.get_dir()
    # The dragon may go forward, left, or right, but never reverse.
    candidates = (facing, facing.get_left(), facing.get_right())
    # Default to forward if every candidate is unsafe.
    best = facing
    # No score has won yet.
    best_score = None
    # Evaluate each allowed heading.
    for direction in candidates:
        # Ignore immediate collisions.
        if not safe_step(direction):
            # Continue with the next direction.
            continue
        # Read the edge under the head.
        tile = ct.get_tile(ct.get_position())
        # Calculate the proposed destination.
        nxt = ct.get_position().add_dir(direction)
        # Read destination resources and occupancy.
        nxt_tile = ct.get_tile(nxt)
        # Preserve the original version's exact priority tuple.
        score = (0 if tile.get_edge(direction).is_portal() else 1, -head_risk(nxt), 1 if nxt_tile.has_pearl() else 0, free_space(nxt), exits(nxt), -visits.get(nxt, 0), -distance(nxt, target))
        # Python tuple ordering matches the C++ array comparison.
        if best_score is None or score > best_score:
            # Adopt the stronger direction.
            best = direction
            # Remember its score for later comparisons.
            best_score = score
    # Return the safest highest-ranked move.
    return best


# Run one independent dragon process.
def main():
    # The engine globals are assigned once at process startup.
    global ct, game
    # Connect to the Battlecode engine.
    ct, game = unswbc.init()
    # Count visits so later versions can avoid loops.
    visits = {}
    # Use map area as the historical pearl-density proxy.
    area = game.width * game.height
    # Split less aggressively on the medium-density maps.
    split_length = 18 if 900 <= area <= 1500 else 12
    # Process turns until this dragon dies or the game ends.
    while unswbc.update(ct, game):
        # Record another visit to the current head tile.
        visits[ct.get_position()] = visits.get(ct.get_position(), 0) + 1
        # Escape any total local trap by splitting.
        if not has_safe_step() and ct.can_split(2):
            # Create a minimum child.
            ct.do_split(2)
        # Otherwise grow a bounded worker swarm after reaching the map-dependent threshold.
        elif ((ct.get_id() > 1 or ct.get_unit_count() == 1) and ct.get_length() >= split_length and
              ct.get_unit_count() < min(24, max(8, area // 96)) and ct.can_split(2)):
            # Create a minimum worker.
            ct.do_split(2)
        else:
            # Use the risk-aware pearl movement.
            ct.make_move(choose_move(visits))
        # Submit the chosen action and wait for the next round.
        unswbc.end_turn()


# Start the bot when this file is executed as a submission.
if __name__ == "__main__":
    # Enter the engine loop.
    main()
