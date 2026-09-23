# UNSW Battlecode 2026

Tournament bot for team `!ghaplebaaz`.

This checkout is the **unpromoted v44 symmetry experiment**, not the active bot.
It scored 8–10 against v41. Do not upload it as champion. Stable source remains
`stable/v41-team-survival` (`3609df0` bot), active submission3116.
[Experiment results and exact active splitting rules](docs/v44-experiments.md).

## Current release — 2026-09-23

`bots/top_clone` at `3609df0` is v41, active server submission 3116 (website version 32). It passed current-map promotion: 50–4 local portfolio, 4–1 paired online versus v36's 2–3. Fresh maps score only 3–5; do not assume universal strength. [Release evidence and rollback](docs/v41-release.md).

```sh
c++ -std=c++20 -O2 tools/tactics_check.cpp -o /tmp/bc-check && /tmp/bc-check
c++ -std=c++20 -O2 bots/top_clone/main.cpp -o /tmp/bc-v41
../.venv/bin/python tools/bench.py /tmp/bc-v41 /path/to/opponent --maps-dir bots/maps/official --metrics-dir /tmp/bc-results
```

For real judge pricing, use toolkit >=0.3.13 with `tools/bench.py --sandbox` and source directories. The wrapper prevents the toolkit's header-stale compiler cache from silently testing the wrong bot.

## Earlier foundation opponents

```sh
../.venv/bin/unswbc run bots/maps/arena.map bots/champion bots/starter
c++ -std=c++20 -O2 -DSTRATEGY_SELF_TEST bots/champion/main.cpp -o /tmp/strategy-test && /tmp/strategy-test
../.venv/bin/python tools/league.py starter=bots/starter stable=bots/champion space=/tmp/bc-space-gate-v1/bots/candidate split=/tmp/bc-split-all-v1/bots/candidate adaptive=bots/candidate
```

- `bots/champion`: stable pearl/countdown baseline.
- `bots/candidate`: current adaptive scorer candidate.
- `bots/starter`: untouched official C++ starter opponent.
- `bots/maps`: official toolkit 0.3.6 maps.
- `tools/bench.py`: two-bot, both-colour map sweep.
- `tools/league.py`: round-robin portfolio sweep.
- `docs`: verified rules, deductions, and experiment ledger.
