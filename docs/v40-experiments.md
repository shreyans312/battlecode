# Temporal harvesting and independent strategy probes

## Motivation and falsifiable mechanisms

**FACT:** v37 passed local portfolio play 45–9 but failed the paired online gate, losing both Average Individuals matches. It is not a promoted champion.

**FACT:** exact replay attribution in 78307 gives our collection as 20 spawned + 2 friendly drops + 6 enemy drops. Opponent: 324 spawned + 347 friendly drops + 14 enemy drops. In 78308 their 1550 pearls include 753 spawned and 765 friendly drops. The original total-collection metric conflates new production with recycling. Attribution now independently matches body-growth accounting in `tools/replay_stats.py`.

**DEDUCTION:** death/reharvest cannot manufacture net length, since a dead length-L dragon returns only ceil(L/2) pearls. Their recycling recovers losses, but a genuine spawn-collection advantage remains. [Death rules](https://game.battlecode.au/docs/death)

**FACT:** the first default-small opportunity separates before combat. In 78307 round 4, both opening dragons have mirrored targets two steps away that spawn at round 9. The opponent detours and collects at round 9; our dragon passes over its target early, then returns at round 13. **HYPOTHESIS:** correctly timed loops beat greedy shortest-path arrival.

## Implemented prototypes (isolated compile-time variants)

- **Temporal harvest:** local beam search, width 24, over eight actual single-move turns. Reconstructs visible own body, checks collision before tail removal, simulates current pearls and the first observed future spawn attempt, and scores early collections. Replans every turn; no resource memory. Other bodies stay fixed as a conservative simplification; unseen exits and portals fall back to the existing policy. Workers only; no invented opponent trajectories. Unit checks cover a visible-food lane, no-food fallback, and leaving a countdown-one destination empty until it can spawn.
- **Longer horizon:** same mechanism with `-DTEMPORAL_HORIZON=16`, not a bundled strategic change.
- **Opportunity field:** `-DFIELD_KERNEL` instead of temporal search; maximize summed inverse-square earliest arrival values for visible upcoming pearls. Rejected if it fails the existing 14/18 v37 current-map baseline; do not blend it into temporal planning.
- **Strict small-worker safety:** `-DSTRICT_KERNEL -DNO_TEMPORAL`; remove the existing small-map exemption from adjacent-enemy-head avoidance. Also test `-DSTRICT_KERNEL` with temporal search to distinguish planning from first-step safety.
- **Founder queen:** `-DFOUNDER_QUEEN -DNO_TEMPORAL`; original dragon ID 0/1 refuses voluntary splits and head-trade roles from birth, while workers continue the existing policy. Emergency splitting remains available. Tests whether primary-score concentration should start before the current late-born-scorer rule.

## Acceptance criteria

Do not promote on a direct champion win alone. Require at least 14/18 on current-map v36 cross-play, no regression below v37's historical 31/36 vs v15/v19, no crashes/invalid actions and judge max below 80M. Stress-map losses must be disclosed. An online candidate must still improve the original five-map paired control by at least two wins; otherwise v36 stays active. No manual ranked matches.

## Results so far

- Temporal 8: 12–6 vs v36, stress 5–3; fails current-map gate. Actual judge on Default Small matches native outcomes, max 7.3M/100M points; zero invalid actions. More early food does not guarantee survival: A-side round-50 population falls to two despite collecting 16 pearls. Do not promote.
- Temporal 16: 15–3 vs v36, 16–2 vs v15, 14–4 vs v19 (45–9 total). Historical 30/36 misses the 31/36 promotion gate; stress 4–4 includes both corridor and both dense losses. Not eligible for promotion. A diagnostic online pair against the same AI submission will test opening economics, not override this gate.
- Opportunity field: 3–15 vs v36. Reject; smoothing across resources diluted immediate collection.
- Strict safety 13–5; safety + temporal-8 13–5; founder queen 14–4. None displaces the selected local candidate. These are separate experiments, not evidence that a composite will improve.

Experiment commit `c674853` defaults to temporal 8; compile flags above define each exact policy. The cleaned `candidate/v40-temporal16` branch removes failed variant switches and fixes horizon 16. Stable production remains v36 submission 3052.

## Judge-cache validity

**FACT:** toolkit 0.3.13 `unswbc/clangtool.py:145–148` hashes compilable `.cpp/.cc/.c` bytes only, not included headers. A header-only horizon change reused the old eight-turn WASM. The first `temporal16-judge` run is INVALID as evidence about temporal 16.

`tools/bench.py --sandbox` now stages both bots under directory names containing hashes of all non-hidden source files. This invalidates the compiler cache after header edits without altering official compiler flags or metering. A runnable self-test changes only a header and checks the namespace changes. The fresh build reproduces native Default Small wins at rounds 115/233, zero invalid actions, max 8.8M/100M points. Do not use direct cached `unswbc run --sandbox` after header-only edits without this workaround or a fresh cache.
