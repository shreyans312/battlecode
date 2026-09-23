#!/usr/bin/env python3
"""Tune the three calculated-sprint policies without changing game scoring."""
import argparse
import hashlib
import json
import os
import shutil
import subprocess
import tempfile
from pathlib import Path

import optuna

from replay_stats import summarize


ROOT = Path(__file__).resolve().parents[1]
DEFAULT_CLI = ROOT / "../.venv/bin/unswbc"
DEFAULT_MAPS = ROOT / "bots/maps/official"


def parameters(trial):
    policy = trial.suggest_categorical("policy", [0, 1, 2])
    p = {
        "policy": policy,
        "target_weight": trial.suggest_float("target_weight", 0.6, 1.4, step=0.1),
        "own_weight": trial.suggest_float("own_weight", 0.6, 1.4, step=0.1),
        "support_weight": trial.suggest_float("support_weight", 0.25, 3.0, step=0.25),
        "target_bonus": trial.suggest_float("target_bonus", -0.2, 0.4, step=0.1),
        "distance_penalty": trial.suggest_float("distance_penalty", 0.0, 0.4, step=0.05),
        "pearl_bonus": trial.suggest_float("pearl_bonus", -0.4, 0.4, step=0.1),
        "lower_id_bonus": trial.suggest_float("lower_id_bonus", -0.4, 0.4, step=0.1),
        "max_steps": trial.suggest_int("max_steps", 3, 6),
        "max_own_length": trial.suggest_int("max_own_length", 4, 8),
        "support_radius": trial.suggest_int("support_radius", 1, 3),
        "min_ratio": 0.75,
    }
    if policy == 0:
        p["threshold"] = trial.suggest_float("linear_threshold", -0.5, 2.5, step=0.25)
    elif policy == 1:
        p["threshold"] = trial.suggest_float("ratio_threshold", 0.5, 1.5, step=0.05)
    else:
        p["threshold"] = trial.suggest_float("hybrid_threshold", -0.5, 2.0, step=0.25)
        p["min_ratio"] = trial.suggest_float("min_ratio", 0.4, 1.2, step=0.05)
    return p


def defines(p):
    names = {
        "policy": "SPRINT_POLICY", "target_weight": "SPRINT_TARGET_WEIGHT",
        "own_weight": "SPRINT_OWN_WEIGHT", "support_weight": "SPRINT_SUPPORT_WEIGHT",
        "threshold": "SPRINT_THRESHOLD", "min_ratio": "SPRINT_MIN_RATIO",
        "target_bonus": "SPRINT_TARGET_BONUS", "distance_penalty": "SPRINT_DISTANCE_PENALTY",
        "pearl_bonus": "SPRINT_PEARL_BONUS", "lower_id_bonus": "SPRINT_LOWER_ID_BONUS",
        "max_steps": "SPRINT_MAX_STEPS", "max_own_length": "SPRINT_MAX_OWN_LENGTH",
        "support_radius": "SPRINT_SUPPORT_RADIUS",
    }
    return [f"-D{names[k]}={v}" for k, v in p.items()]


def compile_bot(source, p, directory):
    digest = hashlib.sha256(json.dumps(p, sort_keys=True).encode()).hexdigest()[:16]
    output = directory / f"candidate-{digest}"
    if not output.exists():
        run = subprocess.run(["c++", "-std=c++20", "-O2", *defines(p), str(source), "-o", str(output)],
                             cwd=ROOT, text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        if run.returncode:
            raise RuntimeError(run.stdout)
    return output


def play(binary, opponents, maps, cli, directory):
    games = []
    environment = {**os.environ, "UNSWBC_NO_UPDATE": "1", "UNSWBC_NO_VSCODE": "1"}
    for opponent_name, opponent in opponents:
        for map_path in maps:
            for side in "AB":
                replay = directory / f"{opponent_name}-{map_path.stem}-{side}.replay"
                bots = [binary, opponent] if side == "A" else [opponent, binary]
                run = subprocess.run([str(cli), "run", "--replay", str(replay), "--no-debug",
                                      str(map_path), *map(str, bots)], cwd=ROOT, text=True,
                                     stdout=subprocess.PIPE, stderr=subprocess.STDOUT, env=environment)
                if run.returncode:
                    raise RuntimeError(run.stdout[-4000:])
                result = summarize(replay.read_bytes())
                enemy = "B" if side == "A" else "A"
                ours, theirs = result["final"][side], result["final"][enemy]
                games.append({"opponent": opponent_name, "map": map_path.stem, "side": side,
                    "result": "win" if result["winner"] == side else "loss" if result["winner"] else "draw",
                    "ours": ours, "theirs": theirs, "rounds": result["rounds"]})
    return games


def rank(games):
    wins = sum(g["result"] == "win" for g in games)
    draws = sum(g["result"] == "draw" for g in games)
    survived = sum(g["ours"]["count"] > 0 for g in games)
    longest = [g["ours"]["longest"] - g["theirs"]["longest"] for g in games]
    total = [g["ours"]["total"] - g["theirs"]["total"] for g in games]
    # Selection is lexicographic, not a weighted reward. Optuna sees wins only;
    # equal-win trials are selected afterward by this exact tuple.
    return (wins, draws, survived, min(longest), sum(longest), min(total), sum(total))


def parse_opponent(value):
    if "=" in value:
        name, path = value.split("=", 1)
    else:
        path = value
        name = Path(path).name
    return name, Path(path).resolve()


def self_test():
    games = [
        {"result": "win", "ours": {"count": 1, "longest": 3, "total": 4},
         "theirs": {"count": 1, "longest": 2, "total": 9}},
        {"result": "loss", "ours": {"count": 1, "longest": 2, "total": 9},
         "theirs": {"count": 1, "longest": 3, "total": 4}},
    ]
    assert rank(games) == (1, 0, 2, -1, 0, -5, 0)
    flags = defines({"policy": 2, "threshold": 0.75})
    assert flags == ["-DSPRINT_POLICY=2", "-DSPRINT_THRESHOLD=0.75"]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, default=ROOT / "bots/top_clone/main.cpp")
    parser.add_argument("--opponent", action="append", help="NAME=/path/to/bot; repeatable")
    parser.add_argument("--train-map", action="append", type=Path)
    parser.add_argument("--holdout-map", action="append", type=Path)
    parser.add_argument("--cli", type=Path, default=DEFAULT_CLI)
    parser.add_argument("--trials", type=int, default=30)
    parser.add_argument("--jobs", type=int, default=1)
    parser.add_argument("--seed", type=int, default=20260923)
    parser.add_argument("--storage", help="Optional Optuna storage URL, e.g. sqlite:////tmp/sprint.db")
    parser.add_argument("--study", default="battlecode-sprint")
    parser.add_argument("--output", type=Path, default=Path("/private/tmp/bc-tuned-sprint"))
    parser.add_argument("--results", type=Path)
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    if args.self_test:
        self_test()
        return
    if not args.opponent:
        parser.error("at least one --opponent is required")
    train = args.train_map or [DEFAULT_MAPS / f"{i}.map" for i in (3, 4, 5, 11, 13, 14)]
    holdout = args.holdout_map or [DEFAULT_MAPS / f"{i}.map" for i in (7, 9, 15)]
    opponents = [parse_opponent(v) for v in args.opponent]
    for path in [args.source, args.cli, *train, *holdout, *(p for _, p in opponents)]:
        if not path.exists():
            parser.error(f"missing: {path}")

    optuna.logging.set_verbosity(optuna.logging.WARNING)
    sampler = optuna.samplers.TPESampler(seed=args.seed, multivariate=True, warn_independent_sampling=False)
    study = optuna.create_study(direction="maximize", sampler=sampler, storage=args.storage,
                                study_name=args.study, load_if_exists=bool(args.storage))
    for policy in range(3):
        study.enqueue_trial({"policy": policy, "target_weight": 1.0, "own_weight": 1.0,
            "support_weight": 2.0, "target_bonus": 0.0, "distance_penalty": 0.0,
            "pearl_bonus": 0.0, "lower_id_bonus": 0.0, "max_steps": 6,
            "max_own_length": 8, "support_radius": 3,
            ("linear_threshold" if policy == 0 else "ratio_threshold" if policy == 1 else "hybrid_threshold"):
                1.0 if policy != 1 else 0.75,
            **({"min_ratio": 0.75} if policy == 2 else {})})

    workspace = tempfile.TemporaryDirectory(prefix="bc-sprint-tune-")
    build_dir = Path(workspace.name) / "build"
    build_dir.mkdir()

    def objective(trial):
        p = parameters(trial)
        trial_dir = Path(workspace.name) / f"trial-{trial.number}"
        trial_dir.mkdir()
        try:
            binary = compile_bot(args.source, p, build_dir)
            games = play(binary, opponents, train, args.cli, trial_dir)
            ordering = rank(games)
            trial.set_user_attr("rank", ordering)
            trial.set_user_attr("parameters", p)
            trial.set_user_attr("games", games)
            print(json.dumps({"trial": trial.number, "wins": ordering[0], "rank": ordering,
                              "policy": p["policy"]}), flush=True)
            return ordering[0]
        except Exception as error:
            trial.set_user_attr("error", str(error))
            return -1

    study.optimize(objective, n_trials=args.trials, n_jobs=args.jobs)
    completed = [t for t in study.trials if "rank" in t.user_attrs]
    if not completed:
        raise SystemExit("no trial completed")
    best = max(completed, key=lambda t: tuple(t.user_attrs["rank"]))
    best_parameters = best.user_attrs["parameters"]
    best_binary = compile_bot(args.source, best_parameters, build_dir)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(best_binary, args.output)
    holdout_dir = Path(workspace.name) / "holdout"
    holdout_dir.mkdir()
    holdout_games = play(args.output, opponents, holdout, args.cli, holdout_dir)
    report = {"best_trial": best.number, "parameters": best_parameters,
              "train_rank": best.user_attrs["rank"], "holdout_rank": rank(holdout_games),
              "holdout_games": holdout_games, "output": str(args.output)}
    print(json.dumps(report, indent=2))
    if args.results:
        args.results.parent.mkdir(parents=True, exist_ok=True)
        args.results.write_text(json.dumps(report, indent=2) + "\n")


if __name__ == "__main__":
    main()
