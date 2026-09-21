# UNSW Battlecode 2026

Tournament bot for team `!ghaplebaaz`.

```sh
../.venv/bin/unswbc run bots/maps/arena.map bots/champion bots/starter
c++ -std=c++20 -O2 -DSTRATEGY_SELF_TEST bots/champion/main.cpp -o /tmp/strategy-test && /tmp/strategy-test
```

- `bots/champion`: stable pearl/countdown baseline.
- `bots/starter`: untouched official C++ starter opponent.
- `bots/maps`: official toolkit 0.3.6 maps.
- `docs`: verified rules, deductions, and experiment ledger.
