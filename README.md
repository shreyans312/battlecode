# UNSW Battlecode 2026

Tournament bot for team `!ghaplebaaz`.

```sh
../.venv/bin/unswbc run bots/maps/arena.map bots/champion bots/starter
c++ -std=c++20 -O2 -DSTRATEGY_SELF_TEST bots/champion/main.cpp -o /tmp/strategy-test && /tmp/strategy-test
../.venv/bin/python tools/league.py starter=bots/starter stable=bots/champion space=/tmp/bc-space-gate-v1/bots/candidate split=/tmp/bc-split-all-v1/bots/candidate adaptive=bots/candidate
```

- `bots/champion`: adaptive scorer v7, the measured local champion.
- `bots/candidate`: mixed economy with opportunistic worker head trades (experimental v8).
- `bots/starter`: untouched official C++ starter opponent.
- `bots/maps`: official toolkit 0.3.6 maps.
- `tools/bench.py`: two-bot, both-colour map sweep.
- `tools/league.py`: round-robin portfolio sweep.
- `docs`: verified rules, deductions, and experiment ledger.
