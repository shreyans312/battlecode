#!/usr/bin/env python3
import argparse
import csv
import re
import subprocess
import sys
import json
import os
import atexit
import hashlib
import shutil
import tempfile
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DEFAULT_CLI = ROOT.parent / ".venv/bin/unswbc"


def judge_sources(source: Path, staging: Path) -> str:
    """0.3.13's WASM cache omits headers: namespace it by ALL source content."""
    source = source.resolve()
    digest = hashlib.sha256()
    for path in sorted(source.rglob("*")):
        relative = path.relative_to(source)
        if not path.is_file() or any(p.startswith(".") or p == "__pycache__" for p in relative.parts):
            continue
        digest.update(str(relative).encode() + b"\0" + path.read_bytes())
    target = staging / f"{source.name}-{digest.hexdigest()[:20]}"
    if not target.exists():
        shutil.copytree(source, target, ignore=shutil.ignore_patterns(".*", "__pycache__"))
    return str(target)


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
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        src = root / "bot"
        src.mkdir()
        (src / "main.cpp").write_text('#include "config.hpp"\n')
        (src / "config.hpp").write_text("constexpr int horizon = 8;\n")
        before = judge_sources(src, root / "staging")
        assert before == judge_sources(src, root / "staging")
        (src / "config.hpp").write_text("constexpr int horizon = 16;\n")
        assert before != judge_sources(src, root / "staging")


def main() -> int:
    parser = argparse.ArgumentParser(description="Run both-colour cross-play on every bundled map")
    parser.add_argument("candidate", nargs="?")
    parser.add_argument("champion", nargs="?")
    parser.add_argument("--cli", default=str(DEFAULT_CLI))
    parser.add_argument("--games-per-map", type=int, default=2)
    parser.add_argument("--map", default="*.map")
    parser.add_argument("--maps-dir", type=Path, default=ROOT / "bots/maps")
    parser.add_argument("--self-test", action="store_true")
    parser.add_argument("--metrics-dir", type=Path, help="Save replays and exact score/death metrics (requires pycapnp)")
    parser.add_argument("--sandbox", action="store_true", help="Use judge C++/Python metering (toolkit >= 0.3.13)")
    args = parser.parse_args()
    if args.self_test:
        self_test()
        return 0
    if not args.candidate or not args.champion:
        parser.error("candidate and champion are required")
    if args.games_per_map < 2 or args.games_per_map % 2:
        parser.error("--games-per-map must be a positive even number")
    if args.sandbox:
        staging = tempfile.TemporaryDirectory(prefix="bc-judge-sources-")
        atexit.register(staging.cleanup)
        args.candidate = judge_sources(Path(args.candidate), Path(staging.name))
        args.champion = judge_sources(Path(args.champion), Path(staging.name))

    writer = csv.writer(sys.stdout)
    fields = ["map", "game", "candidate_side", "result", "rounds", "self", "other", "head", "wall", "no_action"]
    if args.metrics_dir:
        from replay_stats import summarize
        args.metrics_dir.mkdir(parents=True, exist_ok=True)
        fields += ["our_longest", "enemy_longest", "our_total", "enemy_total", "our_count", "enemy_count"]
    writer.writerow(fields)
    for map_path in sorted(args.maps_dir.glob(args.map)):
        for game in range(1, args.games_per_map // 2 + 1):
            for side in "AB":
                bots = [args.candidate, args.champion] if side == "A" else [args.champion, args.candidate]
                replay = args.metrics_dir / f"{map_path.stem}-{game}-{side}.replay" if args.metrics_dir else None
                replay_args = ["--replay", str(replay)] if replay else ["--no-replay"]
                run = subprocess.run(
                    [args.cli, "run", *(["--sandbox"] if args.sandbox else []), *replay_args, "--no-debug", str(map_path), *bots],
                    cwd=ROOT,
                    text=True,
                    stdout=subprocess.PIPE,
                    stderr=subprocess.STDOUT,
                    env={**os.environ, "UNSWBC_NO_UPDATE": "1", "UNSWBC_NO_VSCODE": "1"},
                )
                if run.returncode:
                    print(run.stdout, file=sys.stderr)
                    return run.returncode
                result, rounds, deaths = parse(run.stdout, side)
                row = [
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
                ]
                if replay:
                    metrics = summarize(replay.read_bytes())
                    metrics["runtime"] = re.findall(r"team [AB] points per turn:[^\r\n]+", run.stdout)
                    replay.with_suffix(".json").write_text(json.dumps(metrics, indent=2) + "\n")
                    ours, enemy = metrics["final"][side], metrics["final"]["B" if side == "A" else "A"]
                    row += [ours["longest"], enemy["longest"], ours["total"], enemy["total"], ours["count"], enemy["count"]]
                writer.writerow(row)
                sys.stdout.flush()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
