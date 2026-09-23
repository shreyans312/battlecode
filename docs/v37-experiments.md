# v37: harvest first, preserve the scorer

## Diagnosis (official replays, 2026-09-23)

- **FACT, replay 75982:** v36 was eliminated on Default Small at round 199. Our team collected 7 pearls versus 278, split twice versus 118, and covered 60 tiles versus 144 by round 50. No kamikaze sprint executed. Root hypothesis: economic starvation precedes the combat loss.
- **FACT, replay 75984:** Devil elimination at round 269; 45 versus 1060 collected pearls and 18 versus 429 splits. Opponent deaths alone would have been a misleading metric.
- **FACT, replay 76018:** Trophy survived but lost longest 4–7; our 29 dragons exceeded the opponent's 19. More population did not convert into the primary score.
- **FACT:** current official maps include Devil, Stronghold and Trauma, all missing from our former bundled-only gate. Snapshot: `bots/maps/official`, API map IDs as filenames. Original bundled maps remain intact.

Replay scores are read from the official Cap'n Proto format and independently reconstructed from body events. Both counts/lengths and the lexicographic winner must match the official result or analysis fails. `tools/replay_stats.py` handles local and gzip-compressed server files; schema layout comes from the official 0.3.6 viewer.

## Independent prototypes

At experiment commit `93236bf`, compile `bots/top_clone/main.cpp` with C++20 `-O2 -DTACTIC=N`. The cleaned candidate `288da0d` retains only mode 6; failed strategies were removed from that release.

| N | Mechanism | Initial gate vs v36 | Interpretation |
| --- | --- | --- | --- |
| 0 | v36 unchanged | Control | Existing stable policy |
| 1 | A* sprint to confirmed high-value enemy head; no speculative chase | 6–10 bundled | REJECT: profitable-looking trades lose games |
| 2 | 2–3 step sprint escape when no one-step traffic-safe move exists | 9–7 bundled; 8–10 current maps | PROTOTYPE: strong Schooltime gain, regressions elsewhere |
| 3 | Stop voluntary splits after round 400 with at least four allies | 9–7 bundled; 10–8 current maps | PROTOTYPE: conversion gain, insufficient alone |
| 4 | A* food arrival time plus observed-area recency | 11–7 current maps | REVISE: short-worker economy improves, long-dragon survival regresses |
| 5 | Apply harvest kernel only to non-scorers of length at most four | 13–5 current maps | CANDIDATE: fixes role mismatch |
| 6 | Worker kernel + escape + late banking | 14–4 current maps | CANDIDATE: evaluate historical portfolio and paired online controls |
| 7 | Combined policy with edge-aware adjacent threats | 13–5 vs mode 6; 29–7 vs v15/v19 | REJECT for release: historical regression despite champion win |
| 8 | Edge-aware adjacent threats alone | 12–6 current maps | PROTOTYPE: context-sensitive behavior |

Initial gates use toolkit 0.3.6; modes 5/6 use 0.3.13, nine official maps and both colors. Repeated deterministic games are not independent statistical samples. Do not claim statistical significance from this table.

The harvest kernel stores timestamps of observed/visited coordinates, not pearl locations or enemy bodies. It uses A* to reachable local targets. A pearl due soon competes by `max(travel distance, countdown)`; when no reachable food has low arrival time, newly observed or long-unseen areas become valuable. Established scorers retain the old route policy.

## Promotion gate set before live testing

- Improve on paired v36 unranked controls against the same enemy submissions, maps and team color; at least two additional wins across five games.
- No new invalid actions; judge runtime under 80M points on representative heavy maps.
- Compare against v15/v19, with all nine official maps in both colors, and explicitly record map regressions.
- Preserve v36 as the rollback version. Uploads autoactivate, so restore the control after queuing the candidate's unranked tests until results justify promotion.

## Verified runtime

Toolkit 0.3.13 installed separately at `/private/tmp/bc-judge-v37`; old virtualenv unchanged. Real C++ WASM judge run reproduces the Default Small elimination win at round 113: candidate maximum 6.1M/100M CPU points. Schooltime both colors reproduces longest 92–26 and 102–16; candidate maximum 33.1M, p99 at most 32.1M. Big Empty both colors reproduces 62–61 and 47–62, maximum 6.1M. No invalid actions.

## Portfolio and stress-map follow-up

- **v37 mode 6:** 14–4 vs v36, 15–3 vs v15, 16–2 vs v19: 45–9 total on nine current maps, both colors. v36 scored 12–6 against v15 and 13–5 against v19, so the historical comparison improves 25/36 to 31/36. Default remains a regression against v19.
- **Held-out stress maps, frozen after choosing v37:** 2–6. Dense fields and corridors each lost both colors, including dense-field elimination. This falsifies a universal-robustness claim despite the official-map improvement.
- **v38 scarcity-only switch:** preserve the baseline move when a pearl target exists; invoke worker coverage only when no pearl target exists. Current maps 12–6 vs v36, 16–2 vs v19. Stress maps improve to 5–3, but dense fields remain 0–2. Those fixtures now count as development/stress maps, not an untouched validation set.
- **v39 scorer insurance:** raise the escape trigger from length five to eight. Current-map result falls to 9–9 vs v36; do not promote. A no-escape ablation on dense fields scores 1–1. The evidence does not justify treating every threatened small worker as a scorer.
- Machine-readable current-map scores are in `v37-results.json`. Generated fixture recipe is `tools/adversarial_maps.py`. Deterministic repeats do not add confidence.

## Paired online gate (failed)

v36 controls: 76501/76502 lost Default Small/Devil to Average Individuals submission 2225; 76503 lost Trophy and 76504 won Schooltime against BitShift submission 2807; 78203 won Default against the same BitShift version. Total 2–3. Candidate v37 server submission 3081 (UI version 30) lost both 78307/78308: eliminated at 435/357, collecting 28/64 pearls against 685/1550. More coverage and longer survival did not reverse economic starvation. The remaining three games cannot satisfy the predeclared +2-win gate, so they were not queued. v36 submission 3052 remains active. Do not promote v37 from its local results.

v39 finished 6–2 on development stress maps, but its 9–9 current-map result remains a rejection. UBSan checks pass; combined ASan/UBSan check consumed CPU without terminating and was stopped, so ASan verification is unresolved.

## Reproduction

```sh
c++ -std=c++20 -O2 tools/tactics_check.cpp -o /tmp/bc-tactics-check
/tmp/bc-tactics-check
c++ -std=c++20 -O2 bots/top_clone/main.cpp -o /tmp/bc-v37
../.venv/bin/python tools/bench.py /tmp/bc-v37 /path/to/v36-binary --maps-dir bots/maps/official --metrics-dir /tmp/bc-v37-results
```

For actual judge pricing use toolkit >=0.3.13, pass bot source directories instead of native executables, and add `--sandbox`. `tools/fetch_replay.py` removes authorization on download redirects. Never put the API key in tracked files or command arguments.
