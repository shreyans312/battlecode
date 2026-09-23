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

Schooltime both colors also reproduces native wins, longest 104–33 and 91–50. Candidate max 36.4M/100M points, no invalid actions. UBSan and assert checks pass.

## Online temporal16 result and next causal experiment

Submission 3109, matches 79064/79065 vs AI 2225: both losses, eliminated at 412/371. Default Small improves round-50 population from v37's 3 to 7, versus enemy 10. Total collection rises 28→58; spawned collection 20→45. Devil collection 64→125, spawned 48→74. These do not satisfy the game-outcome objective. v36 remains active.

**FACT:** replay 79064 round 38, dragon 0 at (10,2), length 3, has north/east kelp, west own neck and south friendly head 10. It moves south and kills BOTH allies. Rounds 84 and 88 repeat the same geometry. Three friendly head pairs die in this game; ten in Devil 79065. These are not enemy attacks. The opponent has zero friendly head pairs in these two games.

**HYPOTHESIS v41: team-survival fallback.** When there is no threat-safe move, prefer any genuinely collision-free move; then an unknown portal; if all known moves are fatal, prefer an enemy head, then dying alone, never knowingly kill an ally when a solitary death is available. This is a conditional congestion sacrifice, not a profitable death factory. A fixture reproduces round 38 and requires a kelp choice instead of the friendly head. Only the shared `safety_filter` changes; splitting, harvesting and normal movement remain unchanged.

Prediction: initiated friendly head contacts fall to zero on nonportal maps, early collector losses fall, and round-100 population improves against AI. Counter: opponents can still trap the remaining ally. Kill criterion: portfolio game outcomes regress despite fewer friendly deaths. Test against all nine maps, historical bots and both colors before any promotion.

Follow-up: the zero-contact prediction is confirmed in the two AI online games but NOT universally across local maps. Unknown portal exits and completely packed neighborhoods remain outside this guarantee; the fallback still avoids deliberately reversing into its neck. See `v41-release.md` for the final promotion evidence and fresh-map failures.

The v41 Default Small judge gate reproduces both native elimination wins at rounds 90/92, without invalid actions. Intentional kelp deaths now appear by design; count them separately from illegal output or navigation bugs.
