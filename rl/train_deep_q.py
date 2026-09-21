#!/usr/bin/env python3
import argparse
from array import array
import json
import random
import sys
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "bots/rl"))

from policy import DIRECTIONS, Observation, parse_block
from unswbc.bot import Bot, Pool
from unswbc.engine import EngineModule
from unswbc.run import _resolve

ACTIONS = ("F", "L", "R", "B", "S2", "S3", "SH", "FF", "FL", "FR", "LF", "RF", "LL", "RR",
           "FFF", "FFL", "FFR", "FLF", "FRF", "LFF", "RFF")
PATHS = ACTIONS[7:]
TABLES = 9
BUCKETS = 8192


def relative(facing, offset):
    return DIRECTIONS[(DIRECTIONS.index(facing) + offset) % 4]


def step(row, col, direction):
    dr, dc = {"N": (-1, 0), "E": (0, 1), "S": (1, 0), "W": (0, -1)}[direction]
    return row + dr, col + dc


def edge(obs, row, col, direction):
    if direction == "N": return obs.horizontal[row][col]
    if direction == "S": return obs.horizontal[row + 1][col]
    if direction == "W": return obs.vertical[row][col]
    return obs.vertical[row][col + 1]


def occupied(obs, row, col):
    x, y = obs.tiles[row * 7 + col][:2]
    return (x, y) in obs.bodies


def path_legal(obs, letters):
    if obs.length <= len(letters): return False
    directions = {"F": obs.facing, "L": relative(obs.facing, -1), "R": relative(obs.facing, 1),
                  "B": relative(obs.facing, 2)}
    row = col = 3
    for index, letter in enumerate(letters):
        direction = directions[letter]
        boundary = edge(obs, row, col, direction)
        if boundary == "w": return False
        if boundary != ".": return len(letters) == 1
        row, col = step(row, col, direction)
        if not (0 <= row < 7 and 0 <= col < 7) or occupied(obs, row, col): return False
    return True


def split_sizes(obs):
    return 2, max(2, obs.length // 3), max(2, obs.length // 2)


def action_mask(obs):
    movement = [path_legal(obs, letter) for letter in ACTIONS[:4]]
    splits = [obs.units < 64 and 2 <= size <= obs.length - 2 for size in split_sizes(obs)]
    sprints = [path_legal(obs, path) for path in PATHS]
    mask = movement + splits + sprints
    return mask if any(mask) else [True] + [False] * (len(ACTIONS) - 1)


def command(obs, action):
    if 4 <= action <= 6: return f"SPLIT {split_sizes(obs)[action - 4]}"
    letters = ACTIONS[action]
    directions = {"F": obs.facing, "L": relative(obs.facing, -1), "R": relative(obs.facing, 1),
                  "B": relative(obs.facing, 2)}
    return "MOVE " + "".join(directions[letter] for letter in letters)


def bucket_countdown(value):
    if value < 0: return 0
    if value == 0: return 1
    if value <= 3: return 2
    if value <= 8: return 3
    if value <= 16: return 4
    return 5


def fnv(tag, values):
    value = 1469598103934665603 ^ tag
    for item in values:
        value ^= int(item) & 0xFF
        value = value * 1099511628211 & 0xFFFFFFFFFFFFFFFF
    return value


def cell(obs, row, col):
    x, y, pearl, countdown = obs.tiles[row * 7 + col]
    body = obs.bodies.get((x, y))
    occupant = 0 if body is None else 1 + 2 * (body[0] != obs.team) + int(body[3])
    return occupant, pearl, bucket_countdown(countdown)


def state_keys(obs):
    occupancy, pearls, boundaries = [], [], []
    local, enemy, friendly = [], [], []
    for row in range(7):
        for col in range(7):
            occupant, pearl, countdown = cell(obs, row, col)
            occupancy.append(occupant)
            pearls.extend((pearl, countdown))
            friendly.append(occupant if occupant in (1, 2) else 0)
            enemy.append(occupant if occupant in (3, 4) else 0)
            for direction in DIRECTIONS:
                boundary = edge(obs, row, col, direction)
                boundaries.append(1 if boundary == "w" else 2 if boundary != "." else 0)
            if 2 <= row <= 4 and 2 <= col <= 4:
                local.extend((occupant, pearl, countdown, *boundaries[-4:]))
    global_state = (DIRECTIONS.index(obs.facing), min(obs.length // 2, 31), min(obs.units // 4, 16),
                    min(obs.round // 25, 20))
    summaries = []
    for rows, cols in (((0, 3), (0, 3)), ((0, 3), (4, 7)), ((4, 7), (0, 3)), ((4, 7), (4, 7))):
        cells = [cell(obs, row, col) for row in range(*rows) for col in range(*cols)]
        summaries.extend((sum(v[0] != 0 for v in cells), sum(v[1] for v in cells),
                          min(15, sum(v[2] in (1, 2) for v in cells))))
    return (
        fnv(0, global_state), fnv(1, local + list(global_state)), fnv(2, occupancy), fnv(3, pearls),
        fnv(4, boundaries), fnv(5, friendly), fnv(6, enemy), fnv(7, summaries + list(global_state)),
        fnv(8, occupancy + pearls + boundaries + list(global_state)),
    )


class DeepQ:
    def __init__(self, seed):
        self.table = array("f", [0.0]) * (TABLES * BUCKETS * len(ACTIONS))
        self.rng = random.Random(seed)
        self.episode = 0

    def index(self, table, key, action):
        return ((table * BUCKETS + key % BUCKETS) * len(ACTIONS)) + action

    def values(self, obs):
        return [sum(self.table[self.index(table, key, action)] for table, key in enumerate(state_keys(obs)))
                for action in range(len(ACTIONS))]

    def select(self, obs, training):
        legal = [index for index, allowed in enumerate(action_mask(obs)) if allowed]
        epsilon = max(0.03, 0.65 * (0.985 ** self.episode)) if training else 0.0
        if self.rng.random() < epsilon: return self.rng.choice(legal)
        values = self.values(obs)
        return max((values[index], -index, index) for index in legal)[2]

    def pretrain(self, demonstrations):
        for obs, action in demonstrations:
            for table, key in enumerate(state_keys(obs)):
                index = self.index(table, key, action)
                self.table[index] += 1 / TABLES

    def learn(self, trajectories):
        for trajectory in trajectories.values():
            for transition in reversed(trajectory):
                current = self.values(transition["obs"])[transition["action"]]
                future = 0.0
                if not transition["done"]:
                    values = self.values(transition["next"])
                    future = max(value for value, legal in zip(values, transition["next_mask"]) if legal)
                error = transition["reward"] + 0.985 * future - current
                for table, key in enumerate(state_keys(transition["obs"])):
                    index = self.index(table, key, transition["action"])
                    self.table[index] += 0.3 * error / TABLES
        self.episode += 1

    def save(self, path):
        with path.open("wb") as handle:
            self.table.tofile(handle)


def decoded_action(obs, reply):
    line = next((line for line in reply.decode(errors="replace").splitlines()
                 if line.startswith("MOVE ") or line.startswith("SPLIT ")), "")
    if line.startswith("SPLIT "):
        size = int(line.split()[1])
        candidates = split_sizes(obs)
        action = 4 + min(range(3), key=lambda index: abs(candidates[index] - size))
    elif line.startswith("MOVE "):
        inverse = {obs.facing: "F", relative(obs.facing, -1): "L", relative(obs.facing, 1): "R",
                   relative(obs.facing, 2): "B"}
        letters = "".join(inverse[direction] for direction in line.split()[1])
        action = ACTIONS.index(letters) if letters in ACTIONS else -1
    else:
        return None
    return action if action >= 0 and action_mask(obs)[action] else None


class Episode:
    def __init__(self, learner, team, training):
        self.learner, self.team, self.training = learner, team, training
        self.pending, self.trajectories = {}, defaultdict(list)

    def reply(self, dragon_id, block):
        obs = parse_block(block.decode(), self.team)
        previous = self.pending.pop(dragon_id, None)
        if previous:
            reward = 0.003 + max(0, obs.length - previous["obs"].length)
            if 4 <= previous["action"] <= 6: reward -= 0.01
            previous.update(reward=reward, next=obs, next_mask=action_mask(obs), done=False)
            self.trajectories[dragon_id].append(previous)
        action = self.learner.select(obs, self.training)
        self.pending[dragon_id] = {"obs": obs, "action": action}
        return f"{command(obs, action)}\nINDICATOR DQ:{action}\nENDTURN\n".encode()

    def death(self, dragon_id):
        previous = self.pending.pop(dragon_id, None)
        if previous:
            previous.update(reward=-2.5, next=None, next_mask=None, done=True)
            self.trajectories[dragon_id].append(previous)

    def finish(self, result):
        terminal = 8.0 if result.winner == self.team else -8.0 if result.winner else 0.0
        for dragon_id, previous in self.pending.items():
            previous.update(reward=terminal, next=None, next_mask=None, done=True)
            self.trajectories[dragon_id].append(previous)
        if self.training: self.learner.learn(self.trajectories)


class Arena:
    def __init__(self, opponent):
        argv, cwd, _ = _resolve(str(opponent))
        self.pool = Pool(argv, cwd=str(cwd), size=8)

    def close(self): self.pool.close()

    def run(self, map_path, controlled_team=None, learner=None, training=False, demo_limit=0):
        bots, teams, demos = {}, {}, []
        episode = Episode(learner, controlled_team, training) if learner else None

        def spawn(dragon_id, init):
            team = next(line.split()[1] for line in init.decode().splitlines() if line.startswith("TEAM"))
            teams[dragon_id] = team
            if episode is None or team != controlled_team:
                bots[dragon_id] = Bot(self.pool, init=init, name=str(dragon_id))

        def reply(dragon_id, block):
            if episode and teams[dragon_id] == controlled_team: return episode.reply(dragon_id, block)
            if demo_limit and len(demos) >= demo_limit: return b""
            response = bots[dragon_id].ask(block)
            if demo_limit:
                obs = parse_block(block.decode(), teams[dragon_id])
                action = decoded_action(obs, response)
                if action is not None: demos.append((obs, action))
            return response

        def death(dragon_id, _round, _reason):
            if episode and teams.get(dragon_id) == controlled_team: episode.death(dragon_id)
            bot = bots.pop(dragon_id, None)
            if bot: bot.stop()

        try:
            result = EngineModule().run(map_path.read_bytes(), reply, death, spawn, debug=0)
        finally:
            for bot in bots.values(): bot.stop()
        if episode: episode.finish(result)
        return result, demos


def self_test():
    tiles = [(col, row, int((row, col) == (2, 3)), -1) for row in range(7) for col in range(7)]
    obs = Observation(1, "N", 8, 1, "A", tiles, {}, [["."] * 7 for _ in range(8)], [["."] * 8 for _ in range(7)])
    learner = DeepQ(1)
    assert len(ACTIONS) == 21 and len(state_keys(obs)) == TABLES and all(action_mask(obs))
    assert len(learner.table) == TABLES * BUCKETS * len(ACTIONS)
    assert command(obs, 15) == "MOVE NNW" and command(obs, 5) == "SPLIT 2"


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--episodes", type=int, default=128)
    parser.add_argument("--demos-per-map", type=int, default=750)
    parser.add_argument("--seed", type=int, default=11)
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    if args.self_test: self_test(); return
    maps = sorted((ROOT / "bots/maps").glob("*.map"))
    arena, learner = Arena(ROOT / "bots/champion"), DeepQ(args.seed)
    try:
        demos = []
        for map_path in maps:
            _, rows = arena.run(map_path, demo_limit=args.demos_per_map)
            demos.extend(rows)
            print(f"demo {map_path.stem} samples={len(rows)}", flush=True)
        learner.pretrain(demos)
        training = {"wins": 0, "losses": 0, "draws": 0}
        for episode in range(args.episodes):
            map_path = maps[episode % len(maps)]
            team = "A" if (episode // len(maps)) % 2 == 0 else "B"
            result, _ = arena.run(map_path, team, learner, True)
            outcome = "draws" if result.winner is None else "wins" if result.winner == team else "losses"
            training[outcome] += 1
            print(f"train {episode + 1}/{args.episodes} {map_path.stem} {team} winner={result.winner}", flush=True)
        evaluation = {"wins": 0, "losses": 0, "draws": 0, "games": []}
        for map_path in maps:
            for team in "AB":
                result, _ = arena.run(map_path, team, learner, False)
                outcome = "draws" if result.winner is None else "wins" if result.winner == team else "losses"
                evaluation[outcome] += 1
                evaluation["games"].append({"map": map_path.stem, "team": team, "winner": result.winner})
                print(f"eval {map_path.stem} {team} winner={result.winner}", flush=True)
        output = ROOT / "rl/deep_q_model.bin"
        learner.save(output)
        results = {"seed": args.seed, "episodes": args.episodes, "actions": len(ACTIONS),
                   "state_tables": TABLES, "buckets_per_table": BUCKETS, "demonstrations": len(demos),
                   "training": training, "evaluation": evaluation, "model_bytes": output.stat().st_size}
        (ROOT / "rl/deep_q_results.json").write_text(json.dumps(results, indent=2))
        print(json.dumps(results, indent=2))
    finally:
        arena.close()


if __name__ == "__main__":
    main()
