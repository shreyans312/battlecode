# Strategy and experiment ledger

## Scorer/elimination hybrid rewrite - 2026-09-21

Replaced the standalone elimination bot below with a mode-gated hybrid that reconciles it with the team's `adaptive-scorer-v1` (`bots/candidate`) findings, since local league evidence already falsified pure snake-count-maximizing: `split-all` lost to a real top opponent (Mizuki) with 55 dragons/131 total length versus 21/47, purely because its longest dragon was only 3-5. Scoring is `(alive, longest, total)` lexicographic, so longest dominates in the overwhelming majority of games that don't end in a full elimination.

- **Mode gate.** `LENGTH` mode (protect a scorer) requires the map to be both large (>=32x32, matching candidate's existing threshold) *and* portal-sparse; otherwise `ELIMINATION` mode (no protected scorer, full split pressure). Portal density is a personal running lower bound (`g_seen_portal_ids.size() >= 3`), not a true count -- portals are hidden until seen, so this is necessarily imperfect and improves as a dragon lives longer. Rationale: a portal-dense map lets an enemy appear adjacent with zero warning regardless of raw area, which removes the "safe distance" that justifies protecting a scorer at all.
- **Roles.** `LENGTH` mode: id<2 is SCORER (protected, grows only), everyone else is WORKER. `ELIMINATION` mode: `id % 3 == 0` is FARMER (pearl/countdown only), rest are HUNTER (seeks trades) -- same split as the original elimination bot.
- **Trades.** Guaranteed (lower-ID enemy head, already moved this round) taken by everyone except SCORER. Opportunistic (higher-ID, might dodge) only by HUNTER/WORKER with a unit-count cushion. The scorer skips the whole trade block: head-to-head is always a mutual kill regardless of length, so it has nothing to gain and its entire purpose to lose.
- **Sprint, split by role.** HUNTER/WORKER/FARMER keep the original elimination-race and pocket-escape sprint triggers, and split off a minimum-legal child (2) whenever legal -- uncapped in `ELIMINATION` mode, capped at `LENGTH_MODE_UNIT_CAP=4` total team units in `LENGTH` mode. SCORER never splits and defaults to single steps; its only sprint is a depth-3 exploration (`scorer_sweep_sprint`) that requires the swept pearls to fully offset the length cost (net >= 0) *and* a visible enemy at least as close to one of those pearls as we are ("contested"). An uncontested sweep is mathematically worse than walking the same tiles turn-by-turn (walking has no sprint tax), so it's deliberately excluded. The scorer still gets the same trapped-escape sprint as everyone else -- dying costs everything regardless of role.
- **Sonar relay.** Any dragon that sees an enemy head with a visible-segment lower bound >= 6 encodes `(alert bit, rough compass direction, clamped distance)` and sends it after acting. HUNTER/WORKER dragons relay an unexplained received alert unchanged if they didn't spot something themselves. Receivers never use it to override a real, currently-visible opportunity -- it only breaks ties in `pick_best`'s fallback tiers. Sending is free (sonar goes out after the move, no opportunity cost); the only discipline needed is on the receiving end, since the channel is unauthenticated and can hit either team.

Not yet implemented/measured: any actual match evidence for this hybrid (no local judge is available in this environment -- see below), and the `LENGTH_MODE_UNIT_CAP=4` / `ALERT_LENGTH_THRESHOLD=6` / `PORTAL_DENSE_THRESHOLD=3` constants are reasoned defaults, not tuned. Compiles clean (`-std=c++20`, both `STRATEGY_SELF_TEST` and real mode); self-test asserts pass when linked and run directly (this machine's normal `g++ ... -o` link step fails on anything pulling in libstdc++ -- a local toolchain issue unrelated to this code, worked around by linking with `ld` directly).

## Elimination-focused rewrite - 2026-09-21

Replaced the v0 pure-survival baseline in `bots/champion` with a role-split, aggression-first strategy:

- **Roles.** `dragon_id % 3 == 0` is FARMER (camps lowest-countdown/pearl tiles), the rest are HUNTER (seeks trades and roams toward enemy heads). Deterministic from ID alone since split children start with no parent memory.
- **Pocket-avoiding pathfinding.** Single joint BFS over the 7x7 window tags each reachable tile with its first-step branch; branches below an area threshold (`min(length, 8)`) are rejected unless every branch fails it (graceful degrade), replacing the old "closest pearl, else lowest countdown" rule with the same idea plus flood-fill safety.
- **Portal memory.** No geometry is assumed (mechanics.md trap #2). Every actual single-step portal crossing is recorded as `(tile, direction) -> observed landing`; a portal is only folded into the BFS as a real edge once its landing is both known and currently visible/unoccupied. Unknown portals stay blocked except as a last resort.
- **Elimination trades.** Head-to-head always kills both dragons regardless of length, so it is purely a numbers game. A visible enemy head with a lower ID has already taken its final position this round (ascending-ID turn order) and is a guaranteed trade whenever `unit_count > 1`; a higher-ID head might still dodge and is only taken opportunistically by hunters with `unit_count > 2`.
- **Rare tactical sprints.** Sprinting is never routine. It fires only for a 2-3 step lookahead path onto an eligible enemy head (closing an elimination trade) or, when genuinely trapped, onto the most open reachable tile in vision. Both triggers are geometry-gated, which is what keeps sprint usage rare rather than a probability roll.
- **Growth splitting.** Once length crosses a threshold (starts at 9, +6 after every split) and the unit limit allows it, split off roughly a third of length as a new dragon to grow the living-snake count, but only on a turn where the fallback step is already safe (never substitutes for an escape).

Not yet implemented/measured: pearl-spawn racing sprints, and any cross-play evidence for the new aggression thresholds. Next step is self-play across all toolkit maps (both colours) compared against the v0 baseline on `(alive, longest, total)`, then tune the ID/unit_count trade thresholds and the farmer ratio from that evidence.

## Current stable theory

Preserve at least one dragon; then protect and grow one scorer. On maps at least 32×32, IDs 0/1 are protected scorers while other dragons split at size four. Smaller maps keep full split pressure because local cross-play shows elimination dominates there. This threshold is empirical, not a documented mechanic, and must be retested on withheld maps.

## Baseline v0 - 2026-09-21

Implementation: C++20, official helper, one-step 7x7 BFS. It chooses the closest reachable visible pearl; otherwise the reachable tile with the lowest `(countdown, distance)`. It avoids visible bodies, kelp, and portals while any known-safe non-portal move exists. No proactive sprinting or splitting. The untouched official starter is retained as `bots/starter`.

Self-play on toolkit 0.3.6 maps (same program both colours):

| Map | End | Result | Recorded deaths |
| --- | ---: | --- | --- |
| Colosseum | 92 | draw, elimination | 2 self |
| arena | 67 | B win, elimination | 1 self |
| big_empty | 385 | draw, elimination | 6 self |
| default | 435 | B win, elimination | 6 self, 1 other-body |
| default_small | 150 | draw, elimination | 4 self |
| queen_of_spades | 157 | B win, elimination | 2 self, 1 other-body |
| schooltime | 135 | A win, elimination | 4 self |
| trophy | 53 | draw, elimination | 2 self, 2 head-to-head |

Checks: compiled with `-std=c++20 -O2`; collision/sprint/split/score self-check passes; no crashes, malformed output, no-valid-action deaths, or local timeouts. C++ CPU points remain **UNKNOWN** because the official local sandbox supports Python only. The CLI does not expose longest-dragon length, pearl collection, or cause attribution beyond death events, so a richer evaluator remains required.

Root cause: the bot chooses resource targets without checking whether the first move leaves enough future reachable space. Final self-collision is the symptom; entering a pocket or closing a coil is the earlier decision.

## Split and scorer experiments - 2026-09-21

Public Default-map replays against the live top five showed the same mechanism: each opponent grew from four starts to 7–10 dragons by round 20, kept most workers at length 2–4, and eliminated v4 with 19–46 living dragons. Full-split v5 reproduced the economy but lost to Mizuki at round 500: 55 dragons and 131 total length versus 21 and 47, because longest dragon was 3–5. This directly falsified symmetric split-all as a tournament policy.

The adaptive candidate protects one scorer only on maps at least 32×32. Full local league, eight maps and both colours per pairing:

| Candidate versus | W | D | L |
| --- | ---: | ---: | ---: |
| starter | 15 | 0 | 1 |
| stable v0 | 16 | 0 | 0 |
| space-gate v4 | 14 | 0 | 2 |
| split-all v5 | 10 | 0 | 6 |

Overall: 55–0–9. Per-map against the four-opponent portfolio: Big Empty 8–0; Colosseum, Arena, Default Small, Schooltime, and Trophy 7–1; Default and Queen of Spades 6–2. No crash or no-valid-action failure occurred. The model is active on the official server as v7 `adaptive-scorer-v1`.

## Next five experiments by information/hour

1. **Scorer reliability.** Diagnose the two Default/Queen losses and improve scorer survival without changing worker policy.
2. **Congestion sacrifice.** On Colosseum/Arena only, let a short worker contest a choke when death can block a head or create immediately harvestable pearls. Promote only on higher elimination rate with no scorer-survival regression.
3. **Split threshold calibration.** Test the 32×32 gate on generated maps near the boundary; kill it if topology predicts better than area.
4. **Target timing.** Compare lowest countdown with minimizing `max(arrival_distance, countdown)` and visible-pearl-only roaming.
5. **Portal memory.** Record paired portal edges and permit only exits known clear/reachable; require no non-portal regression.

## Novel hypothesis: sacrificial congestion worker

- **Mechanism:** a length-2/3 non-scorer deliberately claims a choke or head-to-head square, accepting death only when it blocks an enemy route or leaves pearls reachable by a following ally.
- **Required assumptions:** the choke is locally visible; the worker is expendable; a friendly follower or enemy collision makes the death productive.
- **Minimal implementation:** one extra local action score on Colosseum/Arena, never enabled for the scorer.
- **Predicted advantage:** faster elimination and territorial denial on congested maps.
- **Natural counter:** the enemy waits or reroutes, leaving us down a worker.
- **Experiment:** both colours versus split-all and adaptive on the two small maps, with replay inspection of every intentional death.
- **Promotion threshold:** at least +3 games across the eight targeted colour/opponent games and no new scorer death.
- **Kill criterion:** neutral/negative match gain, unrecovered pearls, or any activation outside a verified choke.

## Research matrix

| Idea | Relevant mechanic | Expected advantage | Runtime | Dev | Classification / minimal test |
| --- | --- | --- | --- | --- | --- |
| Visible flood-fill | Survival, snake body | Avoid pockets/coils | low | low | **IMPLEMENT NOW**: score four first steps by reachable visible tiles |
| Time-expanded planning / reservations | Sequential moving bodies | Predict vacated/claimed tiles | medium-high | high | **DEFER**: 7x7 two-ply prototype only after static flood-fill works |
| MAPF / conflict-based search | Many friendly dragons | Reduce congestion | too high per dragon | high | **REJECT now**: no shared state and independent turns make centralized CBS a poor fit; revisit offline coordination protocol |
| Hamiltonian movement | Long-snake survival | Space-preserving cycles | low | medium | **PROTOTYPE** only on open/sparse archetype; kelp, portals, and pearls break a global fixed cycle |
| Voronoi territory | Pearl allocation | Reduce collector overlap | medium | medium | **PROTOTYPE** after persistent map memory |
| Pursuit-evasion / local minimax | Enemy scorer combat | Trap or escape | medium | medium | **PROTOTYPE** 2-ply only in local encounters |
| MCTS | Tactical sequences | Flexible local planning | high/variable | high | **DEFER**: deterministic shallow enumeration is cheaper and diagnosable |
| Multi-agent foraging / swarm allocation | Pearl collection | Coverage with less overlap | low-medium | medium | **PROTOTYPE** deterministic region claims derived from ID/symmetry |
| Minimal sonar protocol | Decentralized team | Share portal/threat/claim info | low | medium | **PROTOTYPE** only after communication-free baseline; must remain spoof-safe |
| Dec-POMDP / POMG policy | Independent 7x7 views | Principled partial observability | prohibitive | very high | **DEFER**: use explicit memory and scripted policies first |
| Bayesian opponent model | Non-transitive meta | Condition aggression/endgame | medium | high | **DEFER** until replay features and opponent portfolio exist |
| Online spawn-interval ID | Hidden pearl gaps | Predict yield regions | low | medium | **PROTOTYPE** min/max bounds from observed resets |
| Contextual bandit | Choose local heuristic | Online adaptation | low | medium | **REVISIT** after contexts/actions have repeated samples |
| Historical self-play | Robustness | Prevent regressions | offline | low | **IMPLEMENT NOW** via Git snapshots and both-colour cross-play |
| Fictitious play / double oracle | Strategy portfolio | Counter mixtures, expose cycles | offline | medium | **PROTOTYPE** on empirical payoff matrix, no RL required |
| PSRO / specialized exploiters | Non-transitive strategies | Robust meta-policy | offline-high | high | **DEFER** until at least 5 distinct archetypes exist |
| AlphaStar-style league | Diverse opponents | Robustness to exploiters | extreme | extreme | **REJECT for now**: simulation/compute and inference gates are unmet |
| Constant tuning / evolutionary search | Thresholds | Cheap gains | offline-low | low | **PROTOTYPE** after evaluator exposes lexicographic outcomes |
| PBT | Dynamic schedules | Phase-dependent thresholds | offline-high | high | **DEFER** until static tuning shows signal |
| MAP-Elites / novelty | Strategy diversity | Discover non-transitive niches | offline-high | medium | **REVISIT** with descriptors such as split rate/aggression/portal use |
| Bayesian optimization | Expensive constants | Sample-efficient tuning | offline-medium | medium | **DEFER**; grid/random search first for few constants |
| Risk-sensitive / CVaR | Unknown maps/opponents | Reduce catastrophic elimination | offline-medium | medium | **PROTOTYPE** promote on worst-map survival as well as mean payoff |
| Robust optimization / domain randomization | Withheld maps | Generalize beyond bundle | offline-medium | medium | **IMPLEMENT NOW** after custom symmetric map generator |
| Curriculum learning | Complex behavior | Stage difficult scenarios | offline-high | medium | **DEFER** until any learned component is justified |
| Imitation from public replays | Strong public tactics | Bootstrap local scoring | offline-high | high | **DEFER**: no labelled actions/state extractor yet |
| Program synthesis / code evolution | Heuristic discovery | Search inspectable policies | offline-high | high | **REVISIT** for small scoring expressions only |
| Adversarial map generation | Edge cases | Reveal brittle logic | offline-medium | medium | **PROTOTYPE** targeted traps/portals first; full generator later |

Research anchors: [PSRO and empirical game-theoretic analysis](https://arxiv.org/abs/1711.00832), [population-based training](https://arxiv.org/abs/1711.09846), [MAP-Elites](https://arxiv.org/abs/1504.04909), and [population-based multi-agent training on randomized environments](https://arxiv.org/abs/1807.01281). Battlecode-specific workflow evidence comes from the [2025 winner postmortem](https://battlecode.org/assets/files/postmortem-2025-just-woke-up.pdf), [2026 runner-up postmortem](https://battlecode.org/assets/files/postmortem-2026-generalized-strokes-theorem.pdf), and [XSquare's guide](https://battlecode.org/assets/files/battlecode-guide-xsquare.pdf): start simple, A/B every map and colour, inspect replays, copy only understood mechanisms, keep changes isolated, and prefer robust primitives over exotic optimization.

## Human parallel tasks

- Watch one representative loss per map and record the earliest move that reduced escape space, not the final collision.
- Design one symmetric map each for a cul-de-sac, narrow coil, unknown portal exit, and two-head race.
- Challenge the scorer hypothesis: describe a map where splitting early should raise final longest length, with a falsifiable threshold.
- Inspect public top battles for whether leading bots split, sprint, camp countdowns, or deliberately avoid portals; record observations without submitting our candidate.
