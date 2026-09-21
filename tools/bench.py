#!/usr/bin/env python3
import argparse
import csv
import re
import subprocess
import sys
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DEFAULT_CLI = ROOT.parent / ".venv/bin/unswbc"


def parse(output: str, candidate_side: str) -> tuple[str, int, Counter]:
    win = re.search(r"team ([AB]) wins after (\d+) rounds", output)
    draw = re.search(r"draw after (\d+) rounds", output)
    if win:
        result, rounds = ("win" if win.group(1) == candidate_side else "loss"), int(win.group(2))
    elif draw:
        result, rounds = "draw", int(draw.group(1))
    else:
        raise ValueError(f"missing match result:\n{output}")
    return result, rounds, Counter(re.findall(r"died: ([^\n\r]+)", output))


def self_test() -> None:
    assert parse("round 2: bot 0 died: hit itself\nteam B wins after 3 rounds", "A") == (
        "loss", 3, Counter({"hit itself": 1})
    )
    assert parse("draw after 500 rounds", "B") == ("draw", 500, Counter())


def main() -> int:
    parser = argparse.ArgumentParser(description="Run both-colour cross-play on every bundled map")
    parser.add_argument("candidate", nargs="?")
    parser.add_argument("champion", nargs="?")
    parser.add_argument("--cli", default=str(DEFAULT_CLI))
    parser.add_argument("--games-per-map", type=int, default=2)
    parser.add_argument("--map", default="*.map")
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    if args.self_test:
        self_test()
        return 0
    if not args.candidate or not args.champion:
        parser.error("candidate and champion are required")
    if args.games_per_map < 2 or args.games_per_map % 2:
        parser.error("--games-per-map must be a positive even number")

    writer = csv.writer(sys.stdout)
    writer.writerow(["map", "game", "candidate_side", "result", "rounds", "self", "other", "head", "wall", "no_action"])
    for map_path in sorted((ROOT / "bots/maps").glob(args.map)):
        for game in range(1, args.games_per_map // 2 + 1):
            for side in "AB":
                bots = [args.candidate, args.champion] if side == "A" else [args.champion, args.candidate]
                run = subprocess.run(
                    [args.cli, "run", "--no-replay", "--no-debug", str(map_path), *bots],
                    cwd=ROOT,
                    text=True,
                    stdout=subprocess.PIPE,
                    stderr=subprocess.STDOUT,
                )
                if run.returncode:
                    print(run.stdout, file=sys.stderr)
                    return run.returncode
                result, rounds, deaths = parse(run.stdout, side)
                writer.writerow([
                    map_path.stem,
                    game,
                    side,
                    result,
                    rounds,
                    deaths["hit itself"],
                    deaths["hit another dragon"],
                    deaths["lost a head-to-head"],
                    deaths["hit a wall"],
                    deaths["no valid action"],
                ])
                sys.stdout.flush()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
