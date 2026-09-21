# Splitting hedge and stronger portal exploration: rejected trials

## Verified explanation of v9

- **FACT (code, `86ed0cd`):** initial IDs below two on maps >=32×32 are protected scorers and never split. Other dragons split two segments whenever legal, normally at length four. There is no split cooldown.
- **FACT (rules):** splitting needs two segments in each resulting dragon and a free team slot. At the 64-dragon cap a worker cannot split. **DEDUCTION:** it may accumulate length while capped, then split repeatedly when slots open. **UNKNOWN:** whether the specific dragon the user observed was capped, a scorer, or a different dragon; no replay/ID was supplied for that observation.
- **FACT (code):** deliberate portal scouting in v9 accepts only length <=3 and runs after the ordinary split decision. **DEDUCTION:** a deliberate scout normally cannot split immediately after crossing unless it grows to at least four.
- **FACT (rules):** a move transports the head; splitting reverses the rear segments, and the old tail becomes the child's head. **DEDUCTION:** a split immediately after portal entry may leave the child at the entrance, not colonize the exit. This is not an always-beneficial operation. [Movement](https://game.battlecode.au/docs/movement), [splitting](https://game.battlecode.au/docs/splitting), [portals](https://game.battlecode.au/docs/kelp-and-portals).

## Tested policies

1. Universal reserve: workers wait for length six, split two, and wait eight rounds before another split. A protected scorer may seed one child when length >=8, team population <=2, and round <250. This performed catastrophically; discard it.
2. Mixed reserve: roughly 25% of dragon IDs are growers that wait for six; the others split at four. Four-round cooldown. Preserve legal emergency splitting when no known-clear ordinary move exists. Initial hash assignment selected both IDs 0 and 2 as growers; the corrected policy enables grower assignment only for ID >=4 with population >=4. This is a heuristic, not a guaranteed population quota.
3. Active portals: length limit raised from three to five, chance from 5%/25% to 15%/50% (normal/stalled), cooldown from 32 to 12 rounds. Allow a portal attempt before an ordinary split. Still exclude protected scorers, teams with fewer than three dragons, previously explored portal IDs and visibly occupied exits.
4. Post-portal split: during the 16-round window after a crossing, allow a one-off legal size-two split when the entire body is visible and every non-head segment links toward the head via an ordinary non-portal edge. Respect an eight-round split cooldown. This checks that the body no longer spans the portal. A legal emergency split may override the normal delay even if it leaves a child behind.

The active-portal experiment includes both traversal and post-exit splitting; it does **not** isolate their individual effects. Initial tests without emergency splitting exposed Colosseum deaths as early as round two. Emergency splitting cannot solve all strategically bad delays: a currently legal move can still lose the initial position.

## Results against frozen v9

Eight bundled maps, both colours, official CLI and official engine outcomes. Each row is 16 completed games. All are development maps; no claim of withheld-map generalization.

| Trial | W–L | Snapshot / notes |
| --- | --- | --- |
| Universal reserve only | 0–16 | Initial prototype, before emergency split correction |
| Universal reserve + active portals | 0–16 | Initial prototype, before emergency split correction |
| Mixed reserve | 5–11 | `a4cc129`, `DISABLE_ACTIVE_PORTALS` |
| Mixed reserve + active portals | 4–12 | `a4cc129` |
| Active portals + post-exit splits | 7–9 | `a4cc129`, `DISABLE_HEDGED_SPLIT` |
| Startup-corrected mixed reserve | 6–10 | `00a3cfb`, `DISABLE_ACTIVE_PORTALS` |
| Startup-corrected mixed reserve + active portals | 5–11 | `00a3cfb` |

112 completed games, zero no-valid-action deaths and zero wall deaths across both sides; other collision deaths remain. An interrupted preliminary portal-only sweep is excluded. Full per-game CSVs are retained in `docs/results/`.

A separate active-portal debug game on Default recorded 26 `portal scout` attempts and eight `post-portal split=2` decisions, then lost at round 484. This verifies that the feature actually executes, not that it helps. Replay: `replays/active-portals-default.replay`. These are attempted portal actions, not a survival-rate measurement.

Optimized self-checks and UBSan passed: legal size/cap checks, cooldown and scorer policy, emergency split fallback, probabilistic gate boundaries, portal occupancy refusal, complete-body checks and rejection of bodies still spanning a portal. Native C++ judge-point margin remains unmeasured.

## Decision

**REJECT promotion of every tested variant.** Restore candidate source to v9; keep local champion and server submission 869 unchanged. Experimental code is retained in historical Git commits, not deployed or left in the current candidate. Keeping larger workers also removes their eligibility for v9's length <=3 head-trade rule; the losses cannot be attributed solely to pearl collection speed.

Next high-information experiment: defer a split only when a concrete local condition says the new child cannot escape or the local area has no spare collection opportunity. Test that single condition with v9's split timing otherwise unchanged. Isolate post-portal splitting separately from increased portal risk before drawing a causal conclusion about either.
