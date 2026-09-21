#!/usr/bin/env python3
import argparse
import csv
import io
import subprocess
import sys
from collections import Counter, defaultdict
from itertools import combinations
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BENCH = ROOT / "tools/bench.py"


def opposite(result: str) -> str:
    return {"win": "loss", "loss": "win", "draw": "draw"}[result]


def play(pair: tuple[tuple[str, str], tuple[str, str]]) -> tuple[str, str, list[dict[str, str]]]:
    (name_a, path_a), (name_b, path_b) = pair
    run = subprocess.run(
        [sys.executable, str(BENCH), path_a, path_b],
        cwd=ROOT,
        text=True,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        check=True,
    )
    return name_a, name_b, list(csv.DictReader(io.StringIO(run.stdout)))


def main() -> int:
    parser = argparse.ArgumentParser(description="Both-colour round-robin league on every bundled map")
    parser.add_argument("bots", nargs="*", metavar="NAME=PATH")
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    if args.self_test:
        assert opposite("win") == "loss" and opposite("draw") == "draw"
        return 0
    if len(args.bots) < 2:
        parser.error("at least two NAME=PATH bots are required")

    bots = [tuple(spec.split("=", 1)) for spec in args.bots]
    if any(len(bot) != 2 or not all(bot) for bot in bots):
        parser.error("bots must be NAME=PATH")

    results = {}
    for pair in combinations(bots, 2):
        name_a, name_b, rows = play(pair)
        results[name_a, name_b] = rows

    names = [name for name, _ in bots]
    print("pair,a_wins,draws,b_wins")
    for (name_a, name_b), rows in results.items():
        counts = Counter(row["result"] for row in rows)
        print(f"{name_a}_vs_{name_b},{counts['win']},{counts['draw']},{counts['loss']}")

    by_map = defaultdict(Counter)
    for (name_a, name_b), rows in results.items():
        for row in rows:
            by_map[name_a, row["map"]][row["result"]] += 1
            by_map[name_b, row["map"]][opposite(row["result"])] += 1
    print("\nmodel,map,wins,draws,losses")
    for name in names:
        for map_name in sorted({key[1] for key in by_map if key[0] == name}):
            counts = by_map[name, map_name]
            print(f"{name},{map_name},{counts['win']},{counts['draw']},{counts['loss']}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
