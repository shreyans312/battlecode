# v37: harvest first, preserve the scorer

## Diagnosis (official replays, 2026-09-23)

- **FACT, replay 75982:** v36 was eliminated on Default Small at round 199. Our team collected 7 pearls versus 278, split twice versus 118, and covered 60 tiles versus 144 by round 50. No kamikaze sprint executed. Root hypothesis: economic starvation precedes the combat loss.
- **FACT, replay 75984:** Devil elimination at round 269; 45 versus 1060 collected pearls and 18 versus 429 splits. Opponent deaths alone would have been a misleading metric.
- **FACT, replay 76018:** Trophy survived but lost longest 4–7; our 29 dragons exceeded the opponent's 19. More population did not convert into the primary score.
- **FACT:** current official maps include Devil, Stronghold and Trauma, all missing from our former bundled-only gate. Snapshot: `bots/maps/official`, API map IDs as filenames. Original bundled maps remain intact.

Replay scores are read from the official Cap'n Proto format and independently reconstructed from body events. Both counts/lengths and the lexicographic winner must match the official result or analysis fails. `tools/replay_stats.py` handles local and gzip-compressed server files; schema layout comes from the official 0.3.6 viewer.

## Independent prototypes

Compile `bots/top_clone/main.cpp` with C++20 `-O2 -DTACTIC=N`. The experiment commit retains all variants; failed strategies will not enter the release.

| N | Mechanism | Initial gate vs v36 | Interpretation |
| --- | --- | --- | --- |
| 0 | v36 unchanged | Control | Existing stable policy |
| 1 | A* sprint to confirmed high-value enemy head; no speculative chase | 6–10 bundled | REJECT: profitable-looking trades lose games |
| 2 | 2–3 step sprint escape when no one-step traffic-safe move exists | 9–7 bundled; 8–10 current maps | PROTOTYPE: strong Schooltime gain, regressions elsewhere |
| 3 | Stop voluntary splits after round 400 with at least four allies | 9–7 bundled; 10–8 current maps | PROTOTYPE: conversion gain, insufficient alone |
| 4 | A* food arrival time plus observed-area recency | 11–7 current maps | REVISE: short-worker economy improves, long-dragon survival regresses |
| 5 | Apply harvest kernel only to non-scorers of length at most four | 13–5 current maps | CANDIDATE: fixes role mismatch |
| 6 | Worker kernel + escape + late banking | 14–4 current maps | CANDIDATE: evaluate historical portfolio and paired online controls |
| 7 | Combined policy with edge-aware adjacent threats | Pending | Correct for kelp-separated heads |
| 8 | Edge-aware adjacent threats alone | Pending | Independent ablation |

Initial gates use toolkit 0.3.6; modes 5/6 use 0.3.13, nine official maps and both colors. Repeated deterministic games are not independent statistical samples. Do not claim statistical significance from this table.

The harvest kernel stores timestamps of observed/visited coordinates, not pearl locations or enemy bodies. It uses A* to reachable local targets. A pearl due soon competes by `max(travel distance, countdown)`; when no reachable food has low arrival time, newly observed or long-unseen areas become valuable. Established scorers retain the old route policy.

## Promotion gate set before live testing

- Improve on paired v36 unranked controls against the same enemy submissions, maps and team color; at least two additional wins across five games.
- No new invalid actions; judge runtime under 80M points on representative heavy maps.
- Compare against v15/v19, with all nine official maps in both colors, and explicitly record map regressions.
- Preserve v36 as the rollback version. Uploads autoactivate, so restore the control after queuing the candidate's unranked tests until results justify promotion.

## Verified runtime

Toolkit 0.3.13 installed separately at `/private/tmp/bc-judge-v37`; old virtualenv unchanged. Real C++ WASM judge run reproduces the Default Small elimination win at round 113: candidate maximum 6.1M/100M CPU points. Schooltime both colors reproduces longest 92–26 and 102–16; candidate maximum 33.1M, p99 at most 32.1M. No invalid actions.

## Reproduction

```sh
c++ -std=c++20 -O2 tools/tactics_check.cpp -o /tmp/bc-tactics-check
/tmp/bc-tactics-check
c++ -std=c++20 -O2 -DTACTIC=6 bots/top_clone/main.cpp -o /tmp/bc-v37
../.venv/bin/python tools/bench.py /tmp/bc-v37 /path/to/v36-binary --maps-dir bots/maps/official --metrics-dir /tmp/bc-v37-results
```

For actual judge pricing use toolkit >=0.3.13, pass bot source directories instead of native executables, and add `--sandbox`. `tools/fetch_replay.py` removes authorization on download redirects. Never put the API key in tracked files or command arguments.
