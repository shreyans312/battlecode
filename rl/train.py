#!/usr/bin/env python3
import argparse
import json
import random
import shutil
import sys
from collections import defaultdict, deque
from pathlib import Path

import torch
from torch import nn

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "bots/rl"))

from policy import ACTIONS, action_mask, command, features, parse_block, q_state
from unswbc.bot import Bot, Pool
from unswbc.engine import EngineModule
from unswbc.run import _resolve


def masked_argmax(values, mask):
    return max((float(value), -i, i) for i, (value, legal) in enumerate(zip(values, mask)) if legal)[2]


class QLearner:
    name = "q"

    def __init__(self, seed=7):
        self.rng = random.Random(seed)
        self.table = defaultdict(lambda: [0.0] * len(ACTIONS))
        self.episode = 0

    def select(self, obs, training):
        mask = action_mask(obs)
        legal = [i for i, value in enumerate(mask) if value]
        epsilon = max(0.05, 0.8 * (0.96 ** self.episode)) if training else 0.0
        action = self.rng.choice(legal) if self.rng.random() < epsilon else masked_argmax(self.table[q_state(obs)], mask)
        return action, None

    def learn(self, trajectories):
        alpha, gamma = 0.25, 0.98
        for trajectory in trajectories.values():
            for step in reversed(trajectory):
                state = q_state(step["obs"])
                future = 0.0 if step["done"] else max(
                    value for value, legal in zip(self.table[q_state(step["next"])], step["next_mask"]) if legal
                )
                old = self.table[state][step["action"]]
                self.table[state][step["action"]] += alpha * (step["reward"] + gamma * future - old)
        self.episode += 1

    def pretrain(self, demonstrations):
        for obs, action in demonstrations:
            self.table[q_state(obs)][action] += 1.0

    def save(self, path):
        path.write_text(json.dumps({"algorithm": "q", "table": dict(self.table)}, separators=(",", ":")))


class DQN(nn.Module):
    def __init__(self):
        super().__init__()
        self.net = nn.Sequential(nn.Linear(497, 32), nn.ReLU(), nn.Linear(32, len(ACTIONS)))

    def forward(self, value):
        return self.net(value)


class DQNLearner:
    name = "dqn"

    def __init__(self, seed=7):
        torch.manual_seed(seed)
        self.rng = random.Random(seed)
        self.model, self.target = DQN(), DQN()
        self.target.load_state_dict(self.model.state_dict())
        self.optimizer = torch.optim.Adam(self.model.parameters(), lr=8e-4)
        self.replay = deque(maxlen=20000)
        self.episode = 0

    def select(self, obs, training):
        mask = action_mask(obs)
        legal = [i for i, value in enumerate(mask) if value]
        epsilon = max(0.05, 0.7 * (0.95 ** self.episode)) if training else 0.0
        if self.rng.random() < epsilon:
            return self.rng.choice(legal), None
        with torch.no_grad():
            values = self.model(torch.tensor(features(obs), dtype=torch.float32)).tolist()
        return masked_argmax(values, mask), None

    def learn(self, trajectories):
        for trajectory in trajectories.values():
            for step in trajectory:
                self.replay.append((features(step["obs"]), step["action"], step["reward"],
                                    None if step["done"] else features(step["next"]), step["next_mask"]))
        if len(self.replay) >= 64:
            for _ in range(min(32, len(self.replay) // 32)):
                batch = self.rng.sample(self.replay, 64)
                states = torch.tensor([item[0] for item in batch], dtype=torch.float32)
                actions = torch.tensor([item[1] for item in batch]).unsqueeze(1)
                rewards = torch.tensor([item[2] for item in batch], dtype=torch.float32)
                predicted = self.model(states).gather(1, actions).squeeze(1)
                targets = rewards.clone()
                live = [i for i, item in enumerate(batch) if item[3] is not None]
                if live:
                    next_states = torch.tensor([batch[i][3] for i in live], dtype=torch.float32)
                    next_values = self.target(next_states)
                    for row, index in enumerate(live):
                        mask = torch.tensor(batch[index][4], dtype=torch.bool)
                        targets[index] += 0.98 * next_values[row].masked_fill(~mask, -1e9).max()
                loss = nn.functional.smooth_l1_loss(predicted, targets.detach())
                self.optimizer.zero_grad()
                loss.backward()
                nn.utils.clip_grad_norm_(self.model.parameters(), 5.0)
                self.optimizer.step()
        self.episode += 1
        if self.episode % 5 == 0:
            self.target.load_state_dict(self.model.state_dict())

    def pretrain(self, demonstrations):
        supervised(self.model, self.optimizer, demonstrations)
        self.target.load_state_dict(self.model.state_dict())

    def save(self, path):
        save_dense(path, "dqn", self.model.net[0], self.model.net[2])


class ActorCritic(nn.Module):
    def __init__(self):
        super().__init__()
        self.body = nn.Linear(497, 32)
        self.actor = nn.Linear(32, len(ACTIONS))
        self.critic = nn.Linear(32, 1)

    def forward(self, value):
        hidden = torch.relu(self.body(value))
        return self.actor(hidden), self.critic(hidden).squeeze(-1)


class PPOLearner:
    name = "ppo"

    def __init__(self, seed=7):
        torch.manual_seed(seed)
        self.model = ActorCritic()
        self.optimizer = torch.optim.Adam(self.model.parameters(), lr=5e-4)
        self.generator = torch.Generator().manual_seed(seed)
        self.episode = 0

    def select(self, obs, training):
        vector = torch.tensor(features(obs), dtype=torch.float32)
        mask = torch.tensor(action_mask(obs), dtype=torch.bool)
        with torch.no_grad():
            logits, value = self.model(vector)
            logits = logits.masked_fill(~mask, -1e9)
            distribution = torch.distributions.Categorical(logits=logits)
            action = distribution.sample() if training else logits.argmax()
        return int(action), (float(distribution.log_prob(action)), float(value))

    def learn(self, trajectories):
        rows = []
        for trajectory in trajectories.values():
            returns, value = [], 0.0
            for step in reversed(trajectory):
                value = step["reward"] + (0.0 if step["done"] else 0.98 * value)
                returns.append(value)
            returns.reverse()
            for step, target in zip(trajectory, returns):
                rows.append((features(step["obs"]), action_mask(step["obs"]), step["action"],
                             step["aux"][0], target, target - step["aux"][1]))
        if not rows:
            return
        states = torch.tensor([row[0] for row in rows], dtype=torch.float32)
        masks = torch.tensor([row[1] for row in rows], dtype=torch.bool)
        actions = torch.tensor([row[2] for row in rows])
        old_log = torch.tensor([row[3] for row in rows], dtype=torch.float32)
        returns = torch.tensor([row[4] for row in rows], dtype=torch.float32)
        advantages = torch.tensor([row[5] for row in rows], dtype=torch.float32)
        advantages = (advantages - advantages.mean()) / (advantages.std() + 1e-6)
        for _ in range(4):
            logits, values = self.model(states)
            distribution = torch.distributions.Categorical(logits=logits.masked_fill(~masks, -1e9))
            ratio = (distribution.log_prob(actions) - old_log).exp()
            policy_loss = -torch.min(ratio * advantages, ratio.clamp(0.8, 1.2) * advantages).mean()
            loss = policy_loss + 0.4 * nn.functional.mse_loss(values, returns) - 0.01 * distribution.entropy().mean()
            self.optimizer.zero_grad()
            loss.backward()
            nn.utils.clip_grad_norm_(self.model.parameters(), 5.0)
            self.optimizer.step()
        self.episode += 1

    def pretrain(self, demonstrations):
        supervised(self.model, self.optimizer, demonstrations)

    def save(self, path):
        save_dense(path, "ppo", self.model.body, self.model.actor)


def save_dense(path, algorithm, first, second):
    def layer(module):
        return {"weight": module.weight.detach().tolist(), "bias": module.bias.detach().tolist()}
    path.write_text(json.dumps({"algorithm": algorithm, "layers": [layer(first), layer(second)]}, separators=(",", ":")))


def supervised(model, optimizer, demonstrations):
    rng = random.Random(7)
    for _ in range(8):
        rng.shuffle(demonstrations)
        for start in range(0, len(demonstrations), 128):
            batch = demonstrations[start:start + 128]
            states = torch.tensor([features(obs) for obs, _ in batch], dtype=torch.float32)
            targets = torch.tensor([action for _, action in batch])
            output = model(states)
            logits = output[0] if isinstance(output, tuple) else output
            loss = nn.functional.cross_entropy(logits, targets)
            optimizer.zero_grad()
            loss.backward()
            optimizer.step()


def decoded_action(obs, reply):
    action_line = next((line for line in reply.decode(errors="replace").splitlines()
                        if line.startswith("MOVE ") or line.startswith("SPLIT ")), "")
    if action_line.startswith("SPLIT "):
        return 4 if action_mask(obs)[4] else None
    if not action_line.startswith("MOVE "):
        return None
    path = action_line.split()[1]
    facing = obs.facing
    left = "WNES"["NESW".index(facing)]
    right = "ESWN"["NESW".index(facing)]
    back = "SWNE"["NESW".index(facing)]
    lookup = {facing: 0, left: 1, right: 2, back: 3,
              facing + facing: 5, facing + left: 6, facing + right: 7}
    action = lookup.get(path)
    return action if action is not None and action_mask(obs)[action] else None


class Episode:
    def __init__(self, learner, team, training):
        self.learner, self.team, self.training = learner, team, training
        self.pending = {}
        self.trajectories = defaultdict(list)

    def reply(self, dragon_id, block):
        obs = parse_block(block.decode(), self.team)
        previous = self.pending.pop(dragon_id, None)
        if previous:
            reward = 0.002 + max(0, obs.length - previous["obs"].length)
            if previous["action"] == 4: reward -= 0.02
            previous.update(reward=reward, next=obs, next_mask=action_mask(obs), done=False)
            self.trajectories[dragon_id].append(previous)
        action, aux = self.learner.select(obs, self.training)
        self.pending[dragon_id] = {"obs": obs, "action": action, "aux": aux}
        return f"{command(obs, action)}\nINDICATOR {self.learner.name}:{action}\nENDTURN\n".encode()

    def death(self, dragon_id):
        previous = self.pending.pop(dragon_id, None)
        if previous:
            previous.update(reward=-2.0, next=None, next_mask=None, done=True)
            self.trajectories[dragon_id].append(previous)

    def finish(self, result):
        terminal = 6.0 if result.winner == self.team else -6.0 if result.winner else 0.0
        for dragon_id, previous in list(self.pending.items()):
            previous.update(reward=terminal, next=None, next_mask=None, done=True)
            self.trajectories[dragon_id].append(previous)
        if self.training:
            self.learner.learn(self.trajectories)


class Arena:
    def __init__(self, opponent):
        argv, cwd, _ = _resolve(str(opponent))
        self.pool = Pool(argv, cwd=str(cwd), size=8)

    def close(self):
        self.pool.close()

    def play(self, learner, map_path, controlled_team, training):
        episode = Episode(learner, controlled_team, training)
        bots, teams = {}, {}

        def spawn(dragon_id, init):
            team = next(line.split()[1] for line in init.decode().splitlines() if line.startswith("TEAM"))
            teams[dragon_id] = team
            if team != controlled_team:
                bots[dragon_id] = Bot(self.pool, init=init, name=str(dragon_id))

        def reply(dragon_id, block):
            return episode.reply(dragon_id, block) if teams[dragon_id] == controlled_team else bots[dragon_id].ask(block)

        def death(dragon_id, _round, _reason):
            if teams.get(dragon_id) == controlled_team:
                episode.death(dragon_id)
            bot = bots.pop(dragon_id, None)
            if bot: bot.stop()

        try:
            result = EngineModule().run(map_path.read_bytes(), reply, death, spawn, debug=0)
        finally:
            for bot in bots.values(): bot.stop()
        episode.finish(result)
        return result

    def demonstrate(self, map_path, limit):
        bots, teams, rows = {}, {}, []

        def spawn(dragon_id, init):
            team = next(line.split()[1] for line in init.decode().splitlines() if line.startswith("TEAM"))
            teams[dragon_id] = team
            bots[dragon_id] = Bot(self.pool, init=init, name=str(dragon_id))

        def reply(dragon_id, block):
            if len(rows) >= limit:
                return b""  # ponytail: end the teaching match once the sample budget is full
            response = bots[dragon_id].ask(block)
            obs = parse_block(block.decode(), teams[dragon_id])
            action = decoded_action(obs, response)
            if action is not None: rows.append((obs, action))
            return response

        def death(dragon_id, _round, _reason):
            bot = bots.pop(dragon_id, None)
            if bot: bot.stop()

        try:
            EngineModule().run(map_path.read_bytes(), reply, death, spawn, debug=0)
        finally:
            for bot in bots.values(): bot.stop()
        return rows


def train_and_evaluate(kind, episodes, seed, output, demonstrations):
    learner = {"q": QLearner, "dqn": DQNLearner, "ppo": PPOLearner}[kind](seed)
    learner.pretrain(demonstrations)
    maps = sorted((ROOT / "bots/maps").glob("*.map"))
    arena = Arena(ROOT / "bots/champion")
    try:
        for episode in range(episodes):
            map_path = maps[episode % len(maps)]
            team = "A" if (episode // len(maps)) % 2 == 0 else "B"
            result = arena.play(learner, map_path, team, True)
            print(f"train {kind} {episode + 1}/{episodes} {map_path.stem} {team} winner={result.winner}", flush=True)
        model_path = output / f"{kind}.json"
        learner.save(model_path)
        wins = losses = draws = 0
        for map_path in maps:
            for team in "AB":
                result = arena.play(learner, map_path, team, False)
                if result.winner is None: draws += 1
                elif result.winner == team: wins += 1
                else: losses += 1
                print(f"eval {kind} {map_path.stem} {team} winner={result.winner}", flush=True)
        return {"algorithm": kind, "episodes": episodes, "wins": wins, "losses": losses, "draws": draws,
                "model": str(model_path.relative_to(ROOT))}
    finally:
        arena.close()


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--algorithm", choices=("q", "dqn", "ppo", "all"), default="all")
    parser.add_argument("--episodes", type=int, default=32)
    parser.add_argument("--seed", type=int, default=7)
    parser.add_argument("--demos-per-map", type=int, default=500)
    args = parser.parse_args()
    if args.episodes < 1: parser.error("--episodes must be positive")
    output = ROOT / "rl/models"
    output.mkdir(parents=True, exist_ok=True)
    kinds = ("q", "dqn", "ppo") if args.algorithm == "all" else (args.algorithm,)
    maps = sorted((ROOT / "bots/maps").glob("*.map"))
    teacher = Arena(ROOT / "bots/champion")
    try:
        demonstrations = []
        for map_path in maps:
            rows = teacher.demonstrate(map_path, args.demos_per_map)
            demonstrations.extend(rows)
            print(f"demo {map_path.stem} samples={len(rows)}", flush=True)
    finally:
        teacher.close()
    results = [train_and_evaluate(kind, args.episodes, args.seed, output, demonstrations) for kind in kinds]
    best = max(results, key=lambda row: (row["wins"] - row["losses"], row["wins"], -row["losses"]))
    shutil.copyfile(ROOT / best["model"], ROOT / "bots/rl/model.json")
    (ROOT / "rl/results.json").write_text(json.dumps({"seed": args.seed, "results": results, "selected": best}, indent=2))
    print(json.dumps({"selected": best, "results": results}, indent=2))


if __name__ == "__main__":
    main()
