"""Python port of Battlecode submission v8: mixed-worker-trades-v1.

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


# Return headings ordered by forward preference, including reverse last.
def directions(facing):
    # Keep deterministic tie-breaking identical to the C++ bot.
    return (facing, facing.get_left(), facing.get_right(), facing.get_opposite())


# Check an ordinary edge and its visible destination.
def safe_step(direction):
    # Read the tile under the head.
    here = ct.get_tile(ct.get_position())
    # Reject missing, blocked, and portal edges for the ordinary pathfinder.
    if here is None or not here.get_edge(direction).is_passable() or here.get_edge(direction).is_portal():
        # This is not a verified ordinary move.
        return False
    # Read the adjacent destination tile.
    ahead = ct.get_tile(ct.get_position().add_dir(direction))
    # Only an empty visible destination is safe.
    return bool(ahead and not ahead.get_dragon())


# Count the visible empty component behind one first step.
def reachable_space(first):
    # Enter the candidate branch.
    start = ct.get_position().add_dir(first)
    # Search it breadth-first.
    queue = deque([start])
    # Avoid processing a position twice.
    seen = {start}
    # Continue until the component is exhausted.
    while queue:
        # Pop the oldest frontier position.
        position = queue.popleft()
        # Read its visible tile.
        tile = ct.get_tile(position)
        # Unknown tiles cannot be expanded.
        if tile is None:
            # Skip this position.
            continue
        # Explore its four neighbours.
        for direction in Direction.get_direction_list():
            # Ignore kelp and portals in this local component calculation.
            if not tile.get_edge(direction).is_passable() or tile.get_edge(direction).is_portal():
                # Try the next edge.
                continue
            # Compute the neighbour position.
            nxt = position.add_dir(direction)
            # Read the neighbour tile.
            nxt_tile = ct.get_tile(nxt)
            # Exclude unknown, occupied, and repeated tiles.
            if nxt_tile is None or nxt_tile.get_dragon() or nxt in seen:
                # Ignore the blocked branch.
                continue
            # Mark the neighbour visited.
            seen.add(nxt)
            # Expand it later.
            queue.append(nxt)
    # Return the verified component size.
    return len(seen)


# Protect the two initial scorers on large maps.
def protect_scorer(dragon_id, width, height):
    # IDs zero and one keep growing instead of splitting.
    return dragon_id < 2 and width * height >= 32 * 32



# Let short expendable workers trade into an equal-or-longer enemy head.
def worker_attack():
    # Long dragons and the last team unit must preserve themselves.
    if ct.get_length() > 3 or ct.get_unit_count() <= 1:
        # No sacrificial attack is allowed.
        return None
    # Read the head tile and its adjacent edges.
    here = ct.get_tile(ct.get_position())
    # Missing vision prevents a verified trade.
    if here is None:
        # Decline the attack.
        return None
    # Inspect all neighbouring tiles.
    for direction in Direction.get_direction_list():
        # Read this edge once.
        edge = here.get_edge(direction)
        # Trades use only ordinary passable edges.
        if not edge.is_passable() or edge.is_portal():
            # Skip blocked and teleporting edges.
            continue
        # Read the neighbouring occupant.
        tile = ct.get_tile(ct.get_position().add_dir(direction))
        # Extract its dragon part if present.
        enemy = tile.get_dragon() if tile else None
        # Require a hostile head.
        if not enemy or not enemy.is_head() or enemy.get_team() == ct.get_team():
            # This direction is not a valid head trade.
            continue
        # Count visible body parts belonging to that enemy dragon.
        visible_length = sum(bool((part := seen.get_dragon()) and part.get_id() == enemy.get_id())
                             for seen in ct.get_tiles())
        # Trade only when the visible enemy is at least as long.
        if visible_length >= ct.get_length():
            # Return the collision direction.
            return direction
    # No worthwhile adjacent trade exists.
    return None



# Choose a move by pocket size first, then pearls, then countdowns.
def choose_move(last_visit=None, claim=None, yield_to_friend=True):
    # Keep the largest visible-space branches only.
    ordered = directions(ct.get_dir())
    # Calculate component size for every safe first step.
    spaces = [reachable_space(direction) if safe_step(direction) else 0 for direction in ordered]
    # Identify the maximum verified space.
    best_space = max(spaces)
    # Seed a breadth-first search at every tied best branch.
    queue = deque()
    # Prevent branches from revisiting the same tile.
    seen = {ct.get_position()}
    # Add tied safe first steps in deterministic order.
    for direction, space in zip(ordered, spaces):
        # Only best nonempty components remain eligible.
        if space != best_space or space == 0:
            # Skip inferior branches.
            continue
        # Calculate the first destination.
        nxt = ct.get_position().add_dir(direction)
        # Add a new position only once.
        if nxt not in seen:
            # Mark it before queuing.
            seen.add(nxt)
            # Store position, originating move, and path distance.
            queue.append((nxt, direction, 1))
    # Forward is the final collision fallback.
    fallback = ct.get_dir()
    # Track whether a verified fallback exists.
    have_fallback = False
    # Rank future pearl spawns by countdown then distance.
    best_countdown = (float("inf"), float("inf"))
    # Track the oldest tile during anti-loop exploration.
    best_explore = (float("inf"), float("inf"), None)
    # Retain a claimed or friend-deferred pearl only as a fallback.
    deferred_pearl = None
    # Search all reachable visible tiles.
    while queue:
        # Pop the nearest queued tile.
        position, first, path_distance = queue.popleft()
        # Read the tile state.
        tile = ct.get_tile(position)
        # Ignore positions that disappeared from vision.
        if tile is None:
            # Continue the search.
            continue
        # The first reachable tile supplies a safe fallback.
        if not have_fallback:
            # Remember its first step.
            fallback = first
            # Mark the fallback valid.
            have_fallback = True
        # Handle live pearls before countdowns or exploration.
        if tile.has_pearl():
            # Later versions can yield to a closer visible friendly head.
            friend_is_closer = False
            # Inspect friendly heads only when this feature is enabled.
            if False and yield_to_friend:
                # Compare every visible friendly head with our path distance.
                for seen_tile in ct.get_tiles():
                    # Read any dragon part on that tile.
                    friend = seen_tile.get_dragon()
                    # Only another friendly head can own the pearl more efficiently.
                    if (friend and friend.is_head() and friend.get_team() == ct.get_team() and
                            friend.get_id() != ct.get_id() and
                            grid_distance(seen_tile.get_position(), position) < path_distance):
                        # Defer to the closer teammate.
                        friend_is_closer = True
                        # No further teammate can change this result.
                        break
            # Take an unclaimed pearl unless a closer friend should have it.
            if (False and claim != position or not False) and not friend_is_closer:
                # Return both movement and claimed resource for sonar callers.
                return first, position
            # Keep the first deferred pearl in case there is no alternative.
            if deferred_pearl is None:
                # Store its first move and position.
                deferred_pearl = (first, position)
        # Anti-loop mode seeks the least recently visited distant tile.
        if last_visit is not None:
            # Read zero for never-visited tiles.
            visited = last_visit.get(position, 0)
            # Lower visit round and greater distance win lexicographically.
            candidate = (visited, -path_distance, first)
            # Compare only the numeric fields because directions are not orderable.
            if candidate[:2] < best_explore[:2]:
                # Adopt this exploration target.
                best_explore = candidate
        # Prefer an earlier countdown, breaking ties by shorter distance.
        countdown = (tile.get_pearl_time(), path_distance)
        # Negative countdown means this tile has no scheduled pearl.
        if countdown[0] >= 0 and countdown < best_countdown:
            # Save the better countdown rank.
            best_countdown = countdown
            # Follow this branch if no live pearl wins.
            fallback = first
        # Expand ordinary visible neighbours.
        for direction in directions(ct.get_dir()):
            # Do not cross kelp or portals in the local BFS.
            if not tile.get_edge(direction).is_passable() or tile.get_edge(direction).is_portal():
                # Try the next direction.
                continue
            # Compute the neighbour coordinate.
            nxt = position.add_dir(direction)
            # Read the neighbour tile.
            nxt_tile = ct.get_tile(nxt)
            # Ignore unknown, occupied, and repeated destinations.
            if nxt_tile is None or nxt_tile.get_dragon() or nxt in seen:
                # Skip the blocked branch.
                continue
            # Mark before queuing to avoid duplicates.
            seen.add(nxt)
            # Preserve the original first step through the BFS.
            queue.append((nxt, first, path_distance + 1))
    # A deferred pearl still beats exploration and countdown camping.
    if deferred_pearl is not None:
        # Return its direction and position.
        return deferred_pearl
    # Anti-loop exploration overrides the normal fallback when active.
    if best_explore[2] is not None:
        # No pearl is claimed during pure exploration.
        return best_explore[2], None
    # Use the first reachable/countdown branch when one exists.
    if have_fallback:
        # Return the movement without a live pearl claim.
        return fallback, None
    # If trapped, allow any passable edge, including a portal or occupied tile.
    here = ct.get_tile(ct.get_position())
    # Inspect deterministic headings when tile data exists.
    if here is not None:
        # Try forward, left, right, then reverse.
        for direction in directions(ct.get_dir()):
            # The engine resolves the desperate move.
            if here.get_edge(direction).is_passable():
                # Return the first legal edge.
                return direction, None
    # With no known edge, preserve the current heading.
    return ct.get_dir(), None


# Run one independent dragon process.
def main():
    # The engine globals are assigned once at process startup.
    global ct, game
    # Connect this process to the engine.
    ct, game = unswbc.init()

    # Process turns until death or game end.
    while unswbc.update(ct, game):
        # Read map dimensions for scorer-role assignment.
        width, height = game.get_map_size()
        # Protect the initial large-map scorers.
        scorer = protect_scorer(ct.get_id(), width, height)
        # Workers first look for profitable adjacent head trades.
        attack = None if scorer else worker_attack()
        # A verified trade has top priority.
        if attack is not None:
            # Collide with the enemy head.
            ct.make_move(attack)
        # Otherwise workers split as aggressively as possible.
        elif not scorer and ct.can_split(2):
            # Create another length-two worker.
            ct.do_split(2)
        else:
            # Remaining dragons forage through the largest visible component.
            move, _ = choose_move()
            # Execute the selected move.
            ct.make_move(move)
        # Finish this turn after exactly one action.
        unswbc.end_turn()


# Start the bot when submitted as a Python program.
if __name__ == "__main__":
    # Enter the engine loop.
    main()
