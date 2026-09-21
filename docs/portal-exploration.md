# Portal exploration release trial

## Why this change

**FACT:** [Photon match 13812](https://game.battlecode.au/visualiser?match=13812) used our v8, on Default Small with **zero portals**. At round 30, Photon had five dragons, longest five and total 17; we had two dragons, longest three and total six. We were eliminated at round 85. The five-game series was 0–5. **DEDUCTION:** portal avoidance cannot explain that first loss. **HYPOTHESIS:** local route repetition prevents early collection; increasing traversal alone will not guarantee an improvement in the final objective.

## Implementation

Based on deployed v8 (`11fa2b2`), not the unpromoted risk/sonar experiment. Keeps v8's economy, split rule, static flood-fill and adjacent worker head trades. The tactical kernel remains a proposal, not implemented. No sonar in this release.

- **Portal risk:** short workers of length at most three, with at least three living teammates including themselves, may cross an adjacent unexplored portal. Initial designated scorers on maps >=32×32 do not scout. The pseudorandom roll uses dragon ID and round, making the policy reproducible.
- Nominal chance is 5% per eligible opportunity, rising to 25% after 12 rounds without growth. The gate runs only when no attack or split was selected. One crossing per portal ID per dragon and a 32-round cooldown. These constants are **HYPOTHESES**, not tuned optima or independent random samples.
- If both ends can be matched in current vision and the exit is occupied, refuse the attempt. Unseen exits remain an explicitly accepted risk. This is exploration, **not** a reusable portal-routing map. The original last-resort escape fallback is unchanged.
- **Anti-loop:** each dragon remembers its visited coordinates. A non-scorer with no growth for 12 rounds that revisits a tile within 12 rounds enters a six-round exploration window (renewed by further repeats). When no reachable visible pearl exists, prefer least-recently-visited reachable cells; among equally old cells, prefer farther BFS destinations. Visible pearls and the maximal-reachable-space safety gate retain priority. Growth resets exploration.
- Debug builds show `portal scout` and `explore`; competitive builds omit indicators. No helper changes or new dependencies.

Portal geometry follows [official rules](https://game.battlecode.au/docs/kelp-and-portals): match portal ID and movement direction on the partner edge, and take the tile across that edge. The locally adjacent tile is **not** the destination. Unknown exits are never classified as known-safe.

## Controlled local results

Each variant played frozen v8 on all eight bundled maps, both colours. Per-game results are in `docs/results/portal-*.csv`. Death counts include both teams. These are development-map results, not withheld-map or live validation.

| Variant | W–L | Decision |
| --- | --- | --- |
| Probabilistic portals only (`62f9af8`) | 7–9 | Do not promote alone |
| Portals + nearest unvisited routing (`6099da0`) | 7–9 | Superseded by frontier routing |
| Portals + farthest least-visited routing | 8–8 | Best portal trial; experimental release at user's explicit request |

Frontier variant: Colosseum 0–2, Arena 1–1, Big Empty 0–2, Default 1–1, Default Small 1–1, Queen of Spades 2–0, Schooltime 1–1, Trophy 2–0. Overall colour split A 5–3, B 3–5. All 48 completed games had zero invalid-action or wall deaths; other collision deaths remained. A superseded deterministic-portal sweep was interrupted after the user requested probabilistic risk and is excluded.

Optimized C++ self-checks and UBSan checks passed for probability boundaries/distribution smoke check, growth reset, cooldown, repeat suppression, occupied exit refusal, scorer protection and visited-cell routing. Native tests do not measure judge CPU points. Portal-only debug Queen game logged one deliberate portal attempt; this does not establish traversal success or economic value.

This is **not a proven upgrade** over v8: local head-to-head is neutral with pronounced map trade-offs. Keep `bots/champion` unchanged and retain deployed v8 submission 742 as rollback. Next tests: frontier-only ablation, the historical portfolio, withheld symmetric maps and a controlled unranked Photon comparison. Do not infer a Photon win from these local results.
