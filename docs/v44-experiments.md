# v44 synchronized spawn hints — unpromoted

Control: v41, source3609df0, active submission3116 (website version32). Status rechecked 2026-09-23: active, 60 wins / 15 losses. No new submission was uploaded or activated in these experiments.

## Verified mechanism

FACT: mirrored tiles share the same live countdown, but either spawn can be blocked. Existing pearls, body occupancy, and death drops need not be symmetric. Countdown resets are random; do not extrapolate beyond an unobserved reset. Sources: [pearls](https://game.battlecode.au/docs/pearls), [map symmetry](https://game.battlecode.au/docs/map-info).

Implementation: retain permanent edge types in an 8 KiB map and a three-candidate symmetry mask. Eliminate axes contradicted by observed structure or simultaneously visible unequal countdowns. No persistent pearl locations or countdown history. Portal IDs are not assumed equal across symmetry; only edge types are compared. Until exactly one symmetry remains, issue no mirrored target. Contradictory evidence disables inference rather than guessing.

A fresh countdown projects one *spawn attempt*, never a guaranteed pearl. Only consider an unseen mirrored target within eight toroidal steps with a current countdown between that distance and12. Reuse the local harvest A* to approach the target through observed empty cells, replanning every turn. Real nearby food and the existing temporal harvester retain priority. This intentionally limited prototype does not claim a complete route through unseen walls or a safe portal exit.

## Evaluation

- UBSan and assertions pass: all three transforms are involutions, edge orientations reflect correctly, unequal pearl presence does not reject symmetry, expired/disabled countdowns are not targets, and all nine official maps retain their actual symmetry.
- Full static map audit uniquely identifies eight maps. Big Empty retains all three possibilities from structure alone; the bot correctly abstains until live countdown evidence distinguishes them. The test audits full static evidence; a live dragon may need many turns to observe enough of it.
- Nine official maps, both colors vs v41: **8–10**, no invalid actions. Default wins2–0; Trauma and Schooltime lose0–2. Not promoted.
- Actual judge Schooltime vs v36:1–1, no invalid actions, candidate maximum35.9M/100M CPU points. Runtime is acceptable; strategy is not yet an improvement.

Raw compact metrics for v42, v43 and v44 are in `september23-ablation-results.json`. Deterministic repeats are not independent samples. Portal and sprint-defense variants are checkpointed separately in `experiment/v42-portal-access` and `experiment/v43-sprint-shield`.

Next hypothesis: mirrored countdowns are better used to rank *already reachable portal exits or contested nearby routes* than to interrupt a productive route for a distant unconfirmed spawn. This needs portal-pair discovery and a counterfactual replay test; do not merge the failed target policy automatically.

## Exact active v41 splitting and sprint behavior

Action priority: escape sprint → emergency split → kamikaze sprint → head trade → trap → strategic split → portal/movement.

Normal split cap:64 if area<=256 or the longer dimension<40; otherwise clamp(floor(area/160),12,24). Thus Trauma/Stronghold12, Schooltime15, Big Empty24; current smaller maps64. A child and parent must each retain at least2, with the team below the hard64 limit.

Before round100 and below32 units, normal splitting produces child2, so length4 splits2+2. After either threshold (except Trophy), newborns with initial length>2 become protected scorers and stop normal splitting. Other workers with ID divisible by5 wait for length>=6 then leave parent2 and give the rest to the child; remaining workers still make child2. On Default only, the divisor is10 until round350 or56 units, then5. Arena always requests child2. Trophy does not use scorer-child protection.

Default freezes normal splitting from round380 for IDs divisible by3. From round400, every map stops normal splitting if at least4 friendly dragons remain. There is no general split cooldown.

Emergency exception: if no traffic-safe one-step move exists and no escape sprint was chosen, split into parent2 + child(L-2), provided legal under the hard64 cap. This bypasses scorer protection, map-specific population targets and the round400 normal-split stop. Thus a large scorer may still split, and observed populations can exceed their normal cap.

Active v41 requests at most3 movement steps per action. Escape sprints need length>=5 and no traffic-safe ordinary step. Kamikaze sprints require map area<=625, population>48, length3–4, ID divisible by3 and no scorer designation; before round450 they may be pursuit rather than a guaranteed hit. These are deterministic, not random. A visual jump of more than3 tiles may be wraparound, teleportation, several turns of playback, or another version; inspect the particular action before assigning a cause.
