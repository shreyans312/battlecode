"""Python port of Battlecode submission v13: scorer-priority-voronoi-v1.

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


# Protect the two initial scorers on large maps.
def protect_scorer(dragon_id, width, height):
    # Only IDs zero and one receive this large-map role.
    return dragon_id < 2 and width * height >= 32 * 32


# Encode a short-lived friendly pearl reservation in one unsigned sonar word.
def claim_message(position, round_num, dragon_id, team):
    # Use a team marker so enemy or accidental messages are ignored.
    marker = 12 if team == unswbc.Team.A else 13
    # Pack marker, sender, round, y, and x into fixed bit fields.
    return ((marker << 28) | ((dragon_id & 127) << 21) | ((round_num & 511) << 12) |
            (position.y << 6) | position.x)


# Parse and retain the newest still-plausible teammate reservation.
class PearlClaim:
    # Start with no remote target.
    def __init__(self):
        # The claimed map position, or None.
        self.target = None
        # The final round on which the claim is trusted.
        self.expires = -1

    # Consume this turn's sonar messages.
    def receive(self):
        # Read the current round once.
        round_num = game.get_round_num()
        # Expire stale memory before parsing new messages.
        if round_num > self.expires:
            # Forget the old target.
            self.target = None
        # Examine every received unsigned word.
        for message in ct.get_sonar_messages():
            # Require our own team's marker.
            if message >> 28 != (12 if ct.get_team() == unswbc.Team.A else 13):
                # Ignore enemy or unrelated sonar.
                continue
            # Ignore our own echoed reservation.
            if ((message >> 21) & 127) == (ct.get_id() & 127):
                # Continue with other messages.
                continue
            # Recover age across the nine-bit round counter wrap.
            age = (round_num - ((message >> 12) & 511) + 512) % 512
            # Recover the six-bit coordinates.
            position = unswbc.Position(message & 63, (message >> 6) & 63)
            # Check whether the target is visible now.
            visible = ct.get_tile(position)
            # Trust only recent, on-map, not-locally-consumed claims.
            if age > 2 or not position.is_in_map() or (visible and not visible.has_pearl()):
                # Reject this claim.
                continue
            # Remember the teammate's target.
            self.target = position
            # Give it a two-round lifetime from send time.
            self.expires = round_num - age + 2
        # Revalidate remembered claims whenever they enter vision.
        if self.target is not None:
            # Read the claimed tile if visible.
            visible = ct.get_tile(self.target)
            # A visible empty target has already been consumed.
            if visible and not visible.has_pearl():
                # Clear the obsolete reservation.
                self.target = None


# Produce the C++ bot's deterministic 0..99 portal-risk roll.
def portal_roll(dragon_id, round_num):
    # Combine dragon and round identifiers in unsigned 32-bit arithmetic.
    value = ((dragon_id * 0x9E3779B9) ^ (round_num * 0x85EBCA6B)) & 0xFFFFFFFF
    # Apply the same integer mixing stages as the submission.
    value ^= value >> 16
    # Mask after multiplication to reproduce uint32 overflow.
    value = (value * 0x7FEB352D) & 0xFFFFFFFF
    # Continue the avalanche mix.
    value ^= value >> 15
    # Reproduce the second uint32 multiplication.
    value = (value * 0x846CA68B) & 0xFFFFFFFF
    # Finish the mix.
    value ^= value >> 16
    # Convert the hash into a percentage roll.
    return value % 100


# Track low-value workers that may cautiously explore unseen portals.
class PortalScout:
    # Initialise per-dragon memory.
    def __init__(self):
        # A negative length means no turn has been observed yet.
        self.previous_length = -1
        # Remember the last round on which growth was observed.
        self.last_growth = 0
        # Put the previous portal crossing far before game start.
        self.last_crossing = -1000
        # Never deliberately retry the same portal ID.
        self.explored = set()

    # Update growth memory from the current state.
    def observe(self):
        # Read the current round.
        round_num = game.get_round_num()
        # Initial observation or increased length counts as growth.
        if self.previous_length < 0 or ct.get_length() > self.previous_length:
            # Remember when resources last paid off.
            self.last_growth = round_num
        # Save length for the next turn.
        self.previous_length = ct.get_length()

    # Select a one-time speculative portal crossing when risk rules allow it.
    def choose(self, roll):
        # Read fixed board dimensions.
        width, height = game.get_map_size()
        # Read the current round once.
        round_num = game.get_round_num()
        # Preserve scorers, long dragons, sparse teams, and crossing cooldowns.
        if (protect_scorer(ct.get_id(), width, height) or ct.get_length() > 3 or
                ct.get_unit_count() < 3 or round_num - self.last_crossing < 32):
            # Portal risk is not justified.
            return None
        # Stalled workers take 25% risk; recently growing workers take 5%.
        if roll >= (25 if round_num - self.last_growth >= 12 else 5):
            # This deterministic roll declines exploration.
            return None
        # Read adjacent edges.
        here = ct.get_tile(ct.get_position())
        # Missing tile data prevents a portal choice.
        if here is None:
            # Decline exploration.
            return None
        # Inspect all four portal candidates.
        for direction in Direction.get_direction_list():
            # Read the edge metadata.
            edge = here.get_edge(direction)
            # Read its stable portal pair ID.
            portal_id = edge.get_portal_id()
            # Require a new valid portal.
            if not edge.is_portal() or portal_id < 0 or portal_id in self.explored:
                # Skip unsafe or repeated candidates.
                continue
            # Assume the paired exit is free until visible evidence says otherwise.
            occupied_exit = False
            # Search visible tiles for the matching physical edge.
            for tile in ct.get_tiles():
                # Ignore the edge we are standing beside.
                if tile.get_position() == ct.get_position():
                    # Continue searching for its partner.
                    continue
                # Compare the same edge orientation and portal ID.
                other = tile.get_edge(direction)
                # Skip unrelated edges.
                if not other.is_portal() or other.get_portal_id() != portal_id:
                    # Continue the partner search.
                    continue
                # Read the visible tile beyond the partner edge.
                exit_tile = ct.get_tile(tile.get_position().add_dir(direction))
                # Occupied visible exits are rejected.
                if exit_tile and exit_tile.get_dragon():
                    # Mark this portal unsafe now.
                    occupied_exit = True
            # Do not cross toward a known occupant.
            if occupied_exit:
                # Try another portal.
                continue
            # Remember this portal so it is never deliberately looped.
            self.explored.add(portal_id)
            # Start the 32-round crossing cooldown.
            self.last_crossing = round_num
            # Return the chosen portal edge.
            return direction
        # No eligible portal was found.
        return None


# Track visits and temporarily enable anti-loop exploration.
class Exploration:
    # Initialise sparse visit memory.
    def __init__(self):
        # Positions absent from the dictionary have never been visited.
        self.last_visit = {}
        # Zero means exploration mode is initially inactive.
        self.until = 0

    # Record this tile and report whether exploration mode is active.
    def update(self, stalled_worker):
        # Read the current round and position.
        round_num = game.get_round_num()
        # Use Position's value hash as the memory key.
        position = ct.get_position()
        # Read the previous visit round, if any.
        last = self.last_visit.get(position, 0)
        # Growing or protected workers stop anti-loop exploration.
        if not stalled_worker:
            # Clear its deadline.
            self.until = 0
        # A recent revisit starts six rounds of exploration.
        elif last > 0 and round_num - last <= 12:
            # Extend the deadline from now.
            self.until = round_num + 6
        # Record the current visit.
        self.last_visit[position] = round_num
        # Activate only for stalled workers before the deadline.
        return stalled_worker and round_num <= self.until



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



# Measure wrapped Manhattan distance for teammate-to-pearl comparisons.
def grid_distance(a, b):
    # Read board dimensions for wraparound.
    width, height = game.get_map_size()
    # Calculate direct axis gaps.
    dx, dy = abs(a.x - b.x), abs(a.y - b.y)
    # Add the shorter wrapped gaps.
    return min(dx, width - dx) + min(dy, height - dy)


# Report whether a tile reaches the boundary of the 7x7 vision window.
def vision_edge(centre, position):
    # Read board dimensions for wrapped offsets.
    width, height = game.get_map_size()
    # Calculate direct axis gaps.
    dx, dy = abs(centre.x - position.x), abs(centre.y - position.y)
    # Radius three is the outer visible ring.
    return min(dx, width - dx) >= 3 or min(dy, height - dy) >= 3


# Flood-fill a visible region while optionally treating one tile as blocked.
def visible_region(start, blocked=None):
    # Seed the search at the enemy head.
    queue = deque([start])
    # Avoid revisiting tiles.
    seen = {start}
    # Count accepted tiles.
    size = 0
    # Track whether an unseen escape might exist beyond vision.
    reaches_edge = False
    # Explore the visible component.
    while queue:
        # Pop the next position.
        position = queue.popleft()
        # Read its tile.
        tile = ct.get_tile(position)
        # Unknown positions do not contribute verified space.
        if tile is None:
            # Skip it.
            continue
        # Count this reachable tile.
        size += 1
        # Mark components that touch uncertain space beyond vision.
        reaches_edge |= vision_edge(ct.get_position(), position)
        # Explore ordinary neighbouring edges.
        for direction in Direction.get_direction_list():
            # Portals and blocked edges are excluded from the proof.
            if not tile.get_edge(direction).is_passable() or tile.get_edge(direction).is_portal():
                # Try another direction.
                continue
            # Compute the neighbour.
            nxt = position.add_dir(direction)
            # Read its tile.
            nxt_tile = ct.get_tile(nxt)
            # Exclude unknown, deliberately blocked, and repeated tiles.
            if nxt_tile is None or nxt == blocked or nxt in seen:
                # Skip this branch.
                continue
            # Body tiles block the region except for the starting enemy head.
            if nxt_tile.get_dragon() and nxt != start:
                # Do not cross dragon bodies.
                continue
            # Mark the neighbour visited.
            seen.add(nxt)
            # Expand it later.
            queue.append(nxt)
    # Return the component size and uncertainty flag.
    return size, reaches_edge


# Move a short worker into a verified articulation tile that seals an enemy pocket.
def choke_trap():
    # Only expendable short workers may attempt the body block.
    if ct.get_length() > 3 or ct.get_unit_count() <= 1:
        # Preserve larger or last dragons.
        return None
    # Inspect every visible hostile head.
    for tile in ct.get_tiles():
        # Read a possible enemy part.
        enemy = tile.get_dragon()
        # Require a hostile head.
        if not enemy or not enemy.is_head() or enemy.get_team() == ct.get_team():
            # Continue searching.
            continue
        # Estimate enemy length from visible parts with the same ID.
        visible_length = sum(bool((part := seen.get_dragon()) and part.get_id() == enemy.get_id())
                             for seen in ct.get_tiles())
        # Do not trap an enemy that is not visibly longer than us.
        if visible_length <= ct.get_length():
            # Try another enemy.
            continue
        # Measure the enemy's currently open region.
        open_size, _ = visible_region(tile.get_position())
        # Test each safe first step as a possible blocking articulation tile.
        for direction in directions(ct.get_dir()):
            # The blocker itself must survive the step.
            if not safe_step(direction):
                # Skip unsafe placements.
                continue
            # Recompute enemy space with our destination removed.
            closed_size, reaches_edge = visible_region(
                tile.get_position(), ct.get_position().add_dir(direction))
            # Accept only small fully visible pockets with a material reduction.
            if not reaches_edge and closed_size <= 6 and open_size >= closed_size + 4:
                # Occupy the verified choke point.
                return direction
    # No locally proven trap exists.
    return None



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
            if True and yield_to_friend:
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
            if (True and claim != position or not True) and not friend_is_closer:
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
    # Connect to the Battlecode engine.
    ct, game = unswbc.init()
    # Maintain cautious portal memory for this dragon.
    scout = PortalScout()
    # Maintain anti-loop visit memory for this dragon.
    exploration = Exploration()
    # Maintain a short-lived teammate pearl claim.
    claim = PearlClaim()
    # Process turns until death or game end.
    while unswbc.update(ct, game):
        # Parse teammate sonar before selecting a resource target.
        claim.receive()
        # Update growth and portal-risk memory.
        scout.observe()
        # Read board dimensions for scorer assignment.
        width, height = game.get_map_size()
        # Protect the original two dragons on large maps.
        scorer = protect_scorer(ct.get_id(), width, height)
        # Enable anti-loop exploration for workers stalled twelve rounds.
        explore = exploration.update(not scorer and game.get_round_num() - scout.last_growth >= 12)
        # Workers first seek a profitable adjacent head trade.
        attack = None if scorer else worker_attack()
        # Choke logic is considered only when no immediate trade exists.
        trap = None if scorer or attack is not None else choke_trap()
        # Execute a verified enemy-head trade first.
        if attack is not None:
            # Move into the hostile head.
            ct.make_move(attack)
        # A locally proven articulation trap is the next tactical priority.
        elif trap is not None:
            # Occupy the choke point.
            ct.make_move(trap)
        # Workers otherwise split whenever possible.
        elif not scorer and ct.can_split(2):
            # Create the minimum length-two child.
            ct.do_split(2)
        else:
            # Roll deterministic portal risk for eligible stalled workers.
            portal = scout.choose(portal_roll(ct.get_id(), game.get_round_num()))
            # Take an approved one-time portal exploration immediately.
            if portal is not None:
                # Cross the portal edge.
                ct.make_move(portal)
                # Finish now so no second action is selected.
                unswbc.end_turn()
                # Continue with the next engine update.
                continue
            # Use visit memory only while anti-loop exploration is active.
            visits = exploration.last_visit if explore else None
            # Select movement and any pearl that should be advertised.
            move, chosen_pearl = choose_move(visits, claim.target, not scorer)
            # Execute the selected ordinary move.
            ct.make_move(move)
            # Share a live pearl target only when teammates exist.
            if chosen_pearl is not None and ct.get_unit_count() > 1:
                # Send the compact two-round reservation.
                ct.send_sonar(claim_message(chosen_pearl, game.get_round_num(), ct.get_id(), ct.get_team()))
        # Finish exactly one action this turn.
        unswbc.end_turn()


# Start the bot when submitted as a Python program.
if __name__ == "__main__":
    # Enter the engine loop.
    main()
