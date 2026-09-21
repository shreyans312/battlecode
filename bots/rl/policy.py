import json
import math
from dataclasses import dataclass
from pathlib import Path

DIRECTIONS = "NESW"
ACTIONS = ("F", "L", "R", "B", "SPLIT", "FF", "FL", "FR")


@dataclass
class Observation:
    round: int
    facing: str
    length: int
    units: int
    team: str
    tiles: list
    bodies: dict
    horizontal: list
    vertical: list


def parse_block(block: str, team: str) -> Observation:
    lines = iter(block.splitlines())
    round_num = int(next(lines).split()[1])
    facing = next(lines).split()[1]
    length = int(next(lines).split()[1])
    units = int(next(lines).split()[1])
    messages = int(next(lines).split()[1])
    for _ in range(messages):
        next(lines)
    tiles = []
    for _ in range(49):
        x, y, pearl, countdown = next(lines).split()
        tiles.append((int(x), int(y), int(pearl), int(countdown)))
    body_count = int(next(lines).split()[1])
    bodies = {}
    for _ in range(body_count):
        body_team, dragon_id, x, y, direction, head = next(lines).split()
        bodies[(int(x), int(y))] = (body_team, int(dragon_id), direction, int(head))
    horizontal = [next(lines).split() for _ in range(8)]
    vertical = [next(lines).split() for _ in range(7)]
    return Observation(round_num, facing, length, units, team, tiles, bodies, horizontal, vertical)


def _edge(obs: Observation, row: int, col: int, direction: str) -> str:
    if direction == "N": return obs.horizontal[row][col]
    if direction == "S": return obs.horizontal[row + 1][col]
    if direction == "W": return obs.vertical[row][col]
    return obs.vertical[row][col + 1]


def _relative(facing: str, offset: int) -> str:
    return DIRECTIONS[(DIRECTIONS.index(facing) + offset) % 4]


def _step(row: int, col: int, direction: str) -> tuple[int, int]:
    dr, dc = {"N": (-1, 0), "E": (0, 1), "S": (1, 0), "W": (0, -1)}[direction]
    return row + dr, col + dc


def _clear(obs: Observation, row: int, col: int, direction: str) -> bool:
    edge = _edge(obs, row, col, direction)
    if edge == "w": return False
    if edge != ".": return True  # portal landing is hidden
    nr, nc = _step(row, col, direction)
    if not (0 <= nr < 7 and 0 <= nc < 7): return False
    x, y = obs.tiles[nr * 7 + nc][:2]
    return (x, y) not in obs.bodies


def action_mask(obs: Observation) -> list[bool]:
    dirs = [_relative(obs.facing, offset) for offset in (0, -1, 1, 2)]
    moves = [_clear(obs, 3, 3, direction) for direction in dirs]
    split = obs.length >= 4 and obs.units < 64
    sprint = []
    for second_offset in (0, -1, 1):
        first = dirs[0]
        row, col = _step(3, 3, first)
        second = _relative(obs.facing, second_offset)
        sprint.append(obs.length > 2 and moves[0] and 0 <= row < 7 and 0 <= col < 7
                      and _clear(obs, row, col, second))
    mask = moves + [split] + sprint
    return mask if any(mask) else [True] + [False] * 7


def features(obs: Observation) -> list[float]:
    out = []
    for row in range(7):
        for col in range(7):
            x, y, pearl, countdown = obs.tiles[row * 7 + col]
            body = obs.bodies.get((x, y))
            friendly = body is not None and body[0] == obs.team
            enemy = body is not None and body[0] != obs.team
            out.extend((
                float(pearl), 0.0 if countdown < 0 else 1.0 / (countdown + 1),
                float(friendly and not body[3]), float(friendly and body[3]),
                float(enemy and not body[3]), float(enemy and body[3]),
            ))
            for direction in DIRECTIONS:
                edge = _edge(obs, row, col, direction)
                out.append(1.0 if edge == "w" else -1.0 if edge != "." else 0.0)
    out.extend(float(obs.facing == direction) for direction in DIRECTIONS)
    out.extend((min(obs.length, 64) / 64, obs.units / 64, obs.round / 500))
    return out


def q_state(obs: Observation) -> str:
    parts = []
    for offset in (0, -1, 1, 2):
        direction = _relative(obs.facing, offset)
        row, col = _step(3, 3, direction)
        edge = _edge(obs, 3, 3, direction)
        body = None
        pearl = 0
        if edge == "." and 0 <= row < 7 and 0 <= col < 7:
            x, y, pearl, _ = obs.tiles[row * 7 + col]
            body = obs.bodies.get((x, y))
        parts.extend((
            int(_clear(obs, 3, 3, direction)), int(pearl), int(edge != "." and edge != "w"),
            int(body is not None and body[0] != obs.team and body[3]),
        ))
    parts.extend((min(obs.length // 3, 7), min(obs.units // 4, 7), min(obs.round // 100, 4)))
    return ",".join(map(str, parts))


def command(obs: Observation, action: int) -> str:
    if action == 4: return "SPLIT 2"
    facing = obs.facing
    left, right, back = _relative(facing, -1), _relative(facing, 1), _relative(facing, 2)
    return (
        f"MOVE {facing}", f"MOVE {left}", f"MOVE {right}", f"MOVE {back}", "SPLIT 2",
        f"MOVE {facing}{facing}", f"MOVE {facing}{left}", f"MOVE {facing}{right}",
    )[action]


class Policy:
    def __init__(self, path: Path):
        self.data = json.loads(path.read_text())

    def values(self, obs: Observation) -> list[float]:
        if self.data["algorithm"] == "q":
            return self.data["table"].get(q_state(obs), [0.0] * len(ACTIONS))
        x = features(obs)
        for layer_index, layer in enumerate(self.data["layers"]):
            x = [sum(weight * value for weight, value in zip(row, x)) + bias
                 for row, bias in zip(layer["weight"], layer["bias"])]
            if layer_index + 1 < len(self.data["layers"]):
                x = [max(0.0, value) for value in x]
        return x

    def act(self, obs: Observation) -> int:
        mask = action_mask(obs)
        values = self.values(obs)
        return max((value, -index, index) for index, (value, legal) in enumerate(zip(values, mask)) if legal)[2]


def _self_test() -> None:
    tiles = [(col, row, int((row, col) == (3, 4)), -1) for row in range(7) for col in range(7)]
    obs = Observation(1, "N", 5, 1, "A", tiles, {}, [["."] * 7 for _ in range(8)], [["."] * 8 for _ in range(7)])
    assert len(features(obs)) == 497
    assert action_mask(obs) == [True] * 8
    assert command(obs, 6) == "MOVE NW"
    obs.horizontal[3][3] = "w"
    assert not action_mask(obs)[0]


if __name__ == "__main__":
    _self_test()
