# v41: current-map release, 2026-09-23

Source commit `3609df0`, `bots/top_clone`. Server submission **3116**, website version **32**, research name **v41-team-survival-research**. Rollback: v36 submission **3052**, source `87c3a7d`. No manually requested ranked games were used.

## What changed and why

Workers use a 16-move local harvest planner that simulates their body and the next observed pearl spawn, replanning each turn. It stores no resources between turns. A* exploration remains the fallback; scorers retain the established route policy.

The decisive addition is **team survival when trapped**. If no threat-safe route exists, first prefer a genuinely empty move over a certain collision. If all known exits are fatal, try a portal, target an enemy head, or choose a non-reversing solitary death against kelp/body rather than kill a friendly head as well. Unknown portal exits and completely packed neighborhoods are not guaranteed safe. This is conditional sacrifice, not indiscriminate kamikaze or a positive-sum death economy. All normal safe moves, splits, and tactical attacks remain as before.

**FACT:** comparing official 79064 (v40) and 79336 (v41), every action is identical until round 38, dragon 0. v40 moves south into ally 10; v41 moves east into kelp. The trapped dragon dies either way, but v41 saves the ally. At round 100 the team has 16 dragons rather than 4. v40 is eliminated; v41 eliminates the same opposing submission at round 433. Friendly head pairs fall from 3 to 0. This isolates the earliest divergence, not merely the final symptom.

## Evidence

| Test | v41 | Comparison |
| --- | --- | --- |
| Nine official maps, both colors vs v36 | 16–2 | v37 14–4 |
| Same maps vs v15 | 17–1 | v37 15–3 |
| Same maps vs v19 | 17–1 | v37 16–2 |
| Combined historical portfolio | **50–4** | v37 45–9 |
| Direct vs temporal16 v40 | 11–7 | Non-transitive behavior remains |
| Development stress suite | 7–1 | v37 2–6; v40 4–4 |
| New frozen hold-out suite | **3–5** | Generalization remains a weakness |
| Paired official unranked games | **4–1** | v36 control 2–3 |

Deterministic repeats are not independent samples. Historical opponents share code, and online testing covers two opponents, one team color and five maps—not the entire ladder. New hold-out losses are corridor-A, both portal games and both sparse games. New dense maps win both colors. Do not call this an all-map champion.

| Map / fixed opponent version | v36 control | v41 | v41 longest A–B |
| --- | --- | --- | --- |
| Default Small / AI 2225 | Loss, 76501 | Win, 79336 | 10–0, elimination |
| Devil / AI 2225 | Loss, 76502 | Loss, 79337 | 3–7, survives round 500 |
| Trophy / BitShift 2807 | Loss, 76503 | Win, 79393 | 4–0, elimination |
| Schooltime / BitShift 2807 | Win, 76504 | Win, 79394 | 60–16 |
| Default / BitShift 2807 | Win, 78203 | Win, 79395 | 17–12 |

Actual judge builds reproduce native Default Small and Schooltime games in both colors. Candidate maximum **36.1M/100M points**, no invalid actions. Unit fixtures cover pearl timing, body collision order, affordable escape, split/scoring legality, and the exact round-38 friendly-head trap. Use `tools/bench.py --sandbox` for the header-cache correctness workaround described in `v40-experiments.md`.

## Alternatives and next experiment

- Keep v41 for current official-map scrims; retain v36 as rollback and an unfamiliar-map comparison, not as proof of optimal unknown-map play.
- No-temporal ablation `9c1db69` beats v41 10–8 directly but loses both Default Small and Trophy colors. Do not promote it on that direct result alone; it needs portfolio and live gates.
- **Next highest-information hypothesis:** only commit short workers to a long temporal plan when its predicted growth reaches splitting length. Otherwise continue exploring. This targets sparse-map camping without a map-name switch; compare it against v41 and the no-temporal ablation, then use a new untouched map set. Separately audit countdown-zero handling on Devil before assuming a new spawn model.

Human replay task: inspect round 38 in [the old loss](https://game.battlecode.au/visualiser?match=79064) and [the new win](https://game.battlecode.au/visualiser?match=79336). Ask whether congestion should be prevented earlier, or whether sacrificing one worker is the cheaper response. A repeatable reverse-color or new-map regression would change the promotion recommendation.

The failed hunting, opportunity-field, unconditional queen and safety variants remain in Git experiment history, not in the release path. Full scores, online timelines and reproducible fixture definitions accompany this checkpoint.
