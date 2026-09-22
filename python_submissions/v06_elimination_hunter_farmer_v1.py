"""Python port of Battlecode submission v6: elimination-hunter-farmer-v1.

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


# Assign one dragon in three to farming and the rest to hunting.
def role_for(dragon_id):
    # Split children can reproduce this role from their ID without shared memory.
    return "farmer" if dragon_id % 3 == 0 else "hunter"


# Return deterministic headings with reverse last.
def directions(facing):
    # Preserve the original tie order.
    return (facing, facing.get_left(), facing.get_right(), facing.get_opposite())


# Accept only ordinary passable edges in verified local searches.
def cardinal_open(tile, direction):
    # Portals are handled separately because their landing is hidden.
    return tile.get_edge(direction).is_passable() and not tile.get_edge(direction).is_portal()


# Find a short ordinary path to one visible target.
def bfs_path(target, max_depth):
    # The head already at target needs no move.
    if ct.get_position() == target:
        # Return an empty path.
        return []
    # Store position and full direction sequence.
    queue = deque([(ct.get_position(), [])])
    # Avoid cycles.
    seen = {ct.get_position()}
    # Search breadth-first for the shortest route.
    while queue:
        # Pop the nearest frontier node.
        position, path = queue.popleft()
        # Respect the tactical depth limit.
        if len(path) >= max_depth:
            # Do not expand deeper.
            continue
        # Read this visible tile.
        tile = ct.get_tile(position)
        # Unknown tiles cannot be expanded.
        if tile is None:
            # Skip the node.
            continue
        # Try all ordinary edges.
        for direction in Direction.get_direction_list():
            # Ignore kelp and portals.
            if not cardinal_open(tile, direction):
                # Try the next edge.
                continue
            # Calculate the next position.
            nxt = position.add_dir(direction)
            # Extend the path by this edge.
            next_path = path + [direction]
            # The final target may contain an enemy head.
            if nxt == target:
                # Return the shortest path.
                return next_path
            # Intermediate tiles must be visible and empty.
            nxt_tile = ct.get_tile(nxt)
            # Reject blocked or repeated nodes.
            if nxt_tile is None or nxt_tile.get_dragon() or nxt in seen:
                # Skip this branch.
                continue
            # Mark the node visited.
            seen.add(nxt)
            # Expand it later.
            queue.append((nxt, next_path))
    # No route inside the visible search exists.
    return None


# Decide whether colliding with an enemy head is a guaranteed useful trade.
def worth_guaranteed_trade(enemy):
    # Lower IDs have already moved this round, and another friendly unit must survive.
    return enemy.get_id() < ct.get_id() and ct.get_unit_count() > 1


# Allow hunters with a larger unit cushion to gamble on later-moving heads.
def worth_opportunistic_trade(enemy, role):
    # Higher IDs may dodge, so farmers never take this risk.
    return role == "hunter" and enemy.get_id() > ct.get_id() and ct.get_unit_count() > 2


# Find all immediately adjacent hostile heads over ordinary edges.
def adjacent_enemy_heads():
    # Collect direction and enemy object pairs.
    found = []
    # Read the current tile.
    here = ct.get_tile(ct.get_position())
    # Missing tile data yields no verified targets.
    if here is None:
        # Return the empty result.
        return found
    # Inspect every neighbour.
    for direction in Direction.get_direction_list():
        # Trades do not speculate through portals.
        if not cardinal_open(here, direction):
            # Try another edge.
            continue
        # Read the neighbour tile.
        tile = ct.get_tile(ct.get_position().add_dir(direction))
        # Read its occupant.
        dragon = tile.get_dragon() if tile else None
        # Keep hostile heads only.
        if dragon and dragon.is_head() and dragon.get_team() != ct.get_team():
            # Store the tactical target.
            found.append((direction, dragon))
    # Return every adjacent head.
    return found


# Find the nearest visible hostile head by direct Manhattan distance.
def nearest_visible_enemy_head():
    # No target has been found yet.
    best = None
    # Infinity lets the first target win.
    best_distance = float("inf")
    # Scan the vision window.
    for tile in ct.get_tiles():
        # Read a possible dragon part.
        dragon = tile.get_dragon()
        # Require a hostile head.
        if not dragon or not dragon.is_head() or dragon.get_team() == ct.get_team():
            # Ignore this tile.
            continue
        # Match the original non-wrapped tactical metric.
        distance = abs(tile.get_position().x - ct.get_position().x) + abs(tile.get_position().y - ct.get_position().y)
        # Keep the closest target.
        if distance < best_distance:
            # Tighten the best distance.
            best_distance = distance
            # Remember its position.
            best = tile.get_position()
    # Return a position or None.
    return best


# Survey visible empty space and resource signals by first-step branch.
def survey():
    # Each branch stores area and its best tactical/resource distances.
    branches = {}
    # Seed from the head without revisiting tiles.
    seen = {ct.get_position()}
    # Search nodes store position, first direction, and distance.
    queue = deque()
    # Read the origin edges.
    origin = ct.get_tile(ct.get_position())
    # Missing origin means no verified branch.
    if origin is None:
        # Return an empty survey and no fallback edge.
        return branches, None
    # Retain one desperate passable edge if all ordinary branches fail.
    fallback = None
    # Seed every ordinary empty neighbour.
    for direction in directions(ct.get_dir()):
        # Portals and occupied ordinary edges become desperate fallbacks only.
        if not cardinal_open(origin, direction):
            # Remember the first passable portal edge.
            if fallback is None and origin.get_edge(direction).is_passable():
                # Save it for a trapped state.
                fallback = direction
            # Do not include it in verified BFS.
            continue
        # Compute the neighbour.
        nxt = ct.get_position().add_dir(direction)
        # Read its tile.
        nxt_tile = ct.get_tile(nxt)
        # Occupied ordinary edges are also desperate fallbacks.
        if nxt_tile is None or nxt_tile.get_dragon():
            # Save the first such legal edge.
            if fallback is None:
                # Remember it.
                fallback = direction
            # Do not enter the body.
            continue
        # Queue a new safe branch once.
        if nxt not in seen:
            # Mark the tile visited.
            seen.add(nxt)
            # Store the first move and distance.
            queue.append((nxt, direction, 1))
    # Explore all reachable visible ordinary space.
    while queue:
        # Pop the nearest tile.
        position, first, path_distance = queue.popleft()
        # Read the tile.
        tile = ct.get_tile(position)
        # Ignore missing data.
        if tile is None:
            # Continue the survey.
            continue
        # Create this first-step branch on demand.
        branch = branches.setdefault(first, {"area": 0, "pearl": float("inf"),
                                             "countdown": (float("inf"), float("inf")),
                                             "enemy": float("inf")})
        # Count another reachable tile.
        branch["area"] += 1
        # Keep the nearest live pearl.
        if tile.has_pearl():
            # Tighten its distance.
            branch["pearl"] = min(branch["pearl"], path_distance)
        # Rank scheduled pearls by countdown then distance.
        if tile.get_pearl_time() >= 0:
            # Retain the best schedule.
            branch["countdown"] = min(branch["countdown"], (tile.get_pearl_time(), path_distance))
        # Hunters also remember the nearest hostile head.
        dragon = tile.get_dragon()
        # Only hostile heads are targets.
        if dragon and dragon.is_head() and dragon.get_team() != ct.get_team():
            # Tighten enemy distance.
            branch["enemy"] = min(branch["enemy"], path_distance)
        # Expand ordinary empty neighbours.
        for direction in directions(ct.get_dir()):
            # Do not cross kelp or portals.
            if not cardinal_open(tile, direction):
                # Try another edge.
                continue
            # Compute and read the neighbour.
            nxt = position.add_dir(direction)
            # Fetch its tile.
            nxt_tile = ct.get_tile(nxt)
            # Exclude unknown, occupied, and repeated tiles.
            if nxt_tile is None or nxt_tile.get_dragon() or nxt in seen:
                # Skip the branch.
                continue
            # Mark before queuing.
            seen.add(nxt)
            # Preserve the originating first step.
            queue.append((nxt, first, path_distance + 1))
    # Return branch metrics and one desperate edge.
    return branches, fallback


# Select the strongest branch with v6's pearl, hunter, then countdown priorities.
def pick_best(branches, role, require_unit_advantage, area_threshold):
    # Ignore branches smaller than the survival threshold.
    eligible = [(direction, branch) for direction, branch in branches.items()
                if branch["area"] >= area_threshold]
    # A nearest live pearl has top priority.
    pearls = [(branch["pearl"], direction) for direction, branch in eligible
              if branch["pearl"] < float("inf")]
    # Return the nearest pearl branch when any exists.
    if pearls:
        # min() compares distance first.
        return min(pearls, key=lambda item: item[0])[1]
    # Hunters with another survivor may chase the nearest enemy head.
    if role == "hunter" and require_unit_advantage:
        # Collect visible head distances.
        enemies = [(branch["enemy"], direction) for direction, branch in eligible
                   if branch["enemy"] < float("inf")]
        # Return the closest enemy branch if found.
        if enemies:
            # Distance is the tactical rank.
            return min(enemies, key=lambda item: item[0])[1]
    # Otherwise camp the earliest and nearest countdown.
    if eligible:
        # Compare countdown tuples exactly as C++ pairs.
        return min(eligible, key=lambda item: item[1]["countdown"])[0]
    # No branch met the area threshold.
    return None


# Choose v6's action: move, sprint, or split.
def choose_action(split_length_threshold):
    # Derive this dragon's deterministic role.
    role = role_for(ct.get_id())
    # Cache length for sprint and split checks.
    length = ct.get_length()
    # Adjacent elimination trades have absolute priority.
    for direction, enemy in adjacent_enemy_heads():
        # Take guaranteed or properly cushioned opportunistic trades.
        if worth_guaranteed_trade(enemy) or worth_opportunistic_trade(enemy, role):
            # Return action kind and payload.
            return "move", direction
    # Search for a visible enemy head within a short sprint.
    target = nearest_visible_enemy_head()
    # Continue only when a target exists.
    if target is not None:
        # Re-read its occupant for trade rules.
        tile = ct.get_tile(target)
        # Extract the enemy object.
        enemy = tile.get_dragon() if tile else None
        # Require a worthwhile collision target.
        if enemy and (worth_guaranteed_trade(enemy) or worth_opportunistic_trade(enemy, role)):
            # Find a route of at most three steps.
            path = bfs_path(target, 3)
            # A sprint must move at least twice and fewer steps than dragon length.
            if path is not None and 2 <= len(path) < length:
                # Return the sprint path.
                return "sprint", path
    # Survey safe visible space after tactical attacks.
    branches, fallback = survey()
    # Demand enough room for the body when possible.
    best = pick_best(branches, role, ct.get_unit_count() > 1, min(length, 8))
    # Relax the area threshold if every branch is small.
    if best is None:
        # Choose the best branch regardless of size.
        best = pick_best(branches, role, ct.get_unit_count() > 1, 0)
    # A safe branch permits growth or movement.
    if best is not None:
        # Split roughly one third after reaching this dragon's rising threshold.
        split_size = max(2, min(length - 2, length // 3))
        # The engine validates the proposed child size.
        if length >= split_length_threshold and ct.can_split(split_size):
            # Return the split action.
            return "split", split_size
        # Otherwise follow the selected branch.
        return "move", best
    # With no safe first step, try a sprint into the most open visible tile.
    candidates = [tile.get_position() for tile in ct.get_tiles()
                  if not tile.get_dragon() and tile.get_position() != ct.get_position()]
    # Rank high-degree and farther tiles first.
    def escape_rank(position):
        # Read the candidate tile.
        tile = ct.get_tile(position)
        # Count ordinary passable edges.
        degree = sum(cardinal_open(tile, direction) for direction in Direction.get_direction_list()) if tile else 0
        # Use non-wrapped Chebyshev distance as in the C++ bot.
        distance = max(abs(position.x - ct.get_position().x), abs(position.y - ct.get_position().y))
        # Higher values should sort first.
        return degree, distance
    # Test the most promising escape destinations first.
    for candidate in sorted(candidates, key=escape_rank, reverse=True):
        # Search as far as length permits.
        path = bfs_path(candidate, max(1, length - 1))
        # A nonempty path shorter than length is a legal sprint.
        if path and len(path) < length:
            # Return the escape sprint.
            return "sprint", path
    # Fall back to a portal, occupied edge, or current heading.
    return "move", fallback if fallback is not None else ct.get_dir()


# Run one independent dragon process.
def main():
    # The engine globals are assigned once at process startup.
    global ct, game
    # Connect to the Battlecode engine.
    ct, game = unswbc.init()
    # Detect whether this is an original round-one dragon.
    first_turn = True
    # The emergency split is enabled only for original dragons.
    emergency_split_available = False
    # Raise this threshold after every strategic split.
    split_length_threshold = 9
    # Process turns until death or game end.
    while unswbc.update(ct, game):
        # Initialise one-shot state on the first engine update.
        if first_turn:
            # Split escape is reserved for round-one processes.
            emergency_split_available = game.get_round_num() == 1
            # Do not repeat initialization.
            first_turn = False
        # Choose the highest-priority action.
        kind, payload = choose_action(split_length_threshold)
        # Execute ordinary movement or an emergency split.
        if kind == "move":
            # Read the current tile once.
            here = ct.get_tile(ct.get_position())
            # Nonordinary edges count as trapped for the one-shot escape.
            trapped = here is None or not cardinal_open(here, payload)
            # Original dragons may split instead of a certain collision.
            if trapped and emergency_split_available and ct.can_split(2):
                # Create a minimum child.
                ct.do_split(2)
                # Consume the escape.
                emergency_split_available = False
            else:
                # Take the selected step.
                ct.make_move(payload)
        # Execute a multi-step tactical or survival sprint.
        elif kind == "sprint":
            # Submit the entire path as one action.
            ct.make_moves(payload)
        else:
            # Execute the selected strategic split.
            ct.do_split(payload)
            # Require six more length before this dragon splits again.
            split_length_threshold += 6
        # Finish exactly one action this turn.
        unswbc.end_turn()


# Start the bot when submitted as a Python program.
if __name__ == "__main__":
    # Enter the engine loop.
    main()
