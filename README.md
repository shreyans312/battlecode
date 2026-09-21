# UNSW Battlecode 2026

Tournament bot for team `!ghaplebaaz`.

```sh
../.venv/bin/unswbc run bots/maps/arena.map bots/champion bots/starter
c++ -std=c++20 -O2 -DSTRATEGY_SELF_TEST bots/champion/main.cpp -o /tmp/strategy-test && /tmp/strategy-test
../.venv/bin/python tools/league.py starter=bots/starter stable=bots/champion space=/tmp/bc-space-gate-v1/bots/candidate split=/tmp/bc-split-all-v1/bots/candidate adaptive=bots/candidate
```

- `bots/champion`: adaptive scorer v7, the measured local champion.
- `bots/candidate`: experimental two-step worker trades + expiring pearl sonar; not deployed. [Loss review and ablations](docs/v8-loss-review.md): 9–7 against frozen v8, insufficient for promotion.
- `bots/starter`: untouched official C++ starter opponent.
- `bots/maps`: official toolkit 0.3.6 maps.
- `tools/bench.py`: two-bot, both-colour map sweep.
- `tools/league.py`: round-robin portfolio sweep.
- `docs`: verified rules, deductions, and experiment ledger.

Deployed v8 is retained at `11fa2b2`; local champion v7 is unchanged. Candidate self-check:

```sh
c++ -std=c++20 -O2 -DSTRATEGY_SELF_TEST bots/candidate/main.cpp -o /tmp/candidate-test && /tmp/candidate-test
git worktree add --detach /tmp/bc-v8 11fa2b2 # only if not already present
../.venv/bin/python tools/bench.py bots/candidate /tmp/bc-v8/bots/candidate --output /tmp/new-crossplay.csv
```

For ablations, compile candidate with `-DDISABLE_SPRINT_ATTACK` or `-DDISABLE_PEARL_SONAR`, then pass the resulting executable to `tools/bench.py`. `-DBOT_DEBUG` enables replay decision indicators; competitive builds omit them. No new dependencies or changes to the official helper.
