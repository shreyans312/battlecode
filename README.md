# UNSW Battlecode 2026

Tournament bot for team `!ghaplebaaz`.

```sh
../.venv/bin/unswbc run bots/maps/arena.map bots/champion bots/starter
c++ -std=c++20 -O2 -DSTRATEGY_SELF_TEST bots/champion/main.cpp -o /tmp/strategy-test && /tmp/strategy-test
../.venv/bin/python tools/league.py starter=bots/starter stable=bots/champion space=/tmp/bc-space-gate-v1/bots/candidate split=/tmp/bc-split-all-v1/bots/candidate adaptive=bots/candidate
```

- `bots/champion`: adaptive scorer v7, the measured local champion.
- `bots/candidate`: v9 portal/frontier policy + two-round directional pearl claims. [Sonar results](docs/sonar-experiments.md): 32–16 across v7/v8/v9; 9–7 versus current v9.
- `bots/starter`: untouched official C++ starter opponent.
- `bots/maps`: official toolkit 0.3.6 maps.
- `tools/bench.py`: two-bot, both-colour map sweep.
- `tools/league.py`: round-robin portfolio sweep.
- `docs`: verified rules, deductions, and experiment ledger.

Rollback v8 is retained at `11fa2b2`; local champion v7 is unchanged. Risk/sonar experiments remain on `experiment/risk-sonar-v9`. Candidate self-check:

Active server submission: experimental v12 `voronoi-traps-v1` (ID 1452), source checkpoint `028753d`.
Measured champion v11 `directional-claims-v1` (ID 900) remains available for rollback.

```sh
c++ -std=c++20 -O2 -DSTRATEGY_SELF_TEST bots/candidate/main.cpp -o /tmp/candidate-test && /tmp/candidate-test
git worktree add --detach /tmp/bc-v8 11fa2b2 # only if not already present
../.venv/bin/python tools/bench.py bots/candidate /tmp/bc-v8/bots/candidate --output /tmp/new-crossplay.csv
```

`-DBOT_DEBUG` enables replay decision indicators; competitive builds omit them. No new dependencies or changes to the official helper. The risk/sonar branch has its own ablation switches; this portal release does not include those unpromoted mechanisms.

Latest [split/portal hedge trials](docs/split-portal-hedge.md): 112 completed games; none beat frozen v9. Failed variants remain in Git history, and candidate source was restored to v9.
