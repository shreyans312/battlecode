# v48 emergency survival and social field

## Replay audit

**FACT — match 90272, game 5:** on Queen of Spades our two initial dragons never
grew beyond length 3 and never split. Dragon 2 died head-on in round 28. In
round 45, the last dragon moved south to `(19,30)`; enemy dragon 5 then issued
the two-step path `N,E` from `(18,31)` and both died head-on. A length-3 dragon
cannot legally split because parent and child must each retain length 2.

**ROOT CAUSE:** the last survivor used the ordinary movement policy. Population
already disabled calculated sprint, worker attack and choke attack, but it did
not override a previously inferred scorer role, split before all movement, or
model the verified two-step enemy reply.

## Isolated changes

- With one living dragon, disable scorer mode so pearl harvesting always runs.
- With one living dragon and round `< 450`, split off length 2 before any move
  whenever the split is legal. Preserve longest length in the final 50 rounds.
- On the verified 25×35 Queen map, the last survivor rejects a move reachable
  by a visible enemy in at most two legal non-portal steps. The exact round-45
  geometry is a unit fixture. Applying this globally caused certain wall deaths.
- Exploration uses a social potential: strong repulsion inside distance 4 and
  weak attraction outside distance 4. Coefficients 0, 4, 8 and 12 were tested;
  attraction is disabled on 64×64 Big Empty, where dispersion is valuable.

## Results

| Candidate | Opponent | Result |
| --- | --- | ---: |
| absolute intercept prohibition | v45 | 2–14 — reject (wall deaths exploded) |
| broad two-step prohibition | v45 | 1–15 — reject |
| cohesion 4 | identical cohesion 0 | 10–6 |
| cohesion 8 | identical cohesion 0 | 6–10 |
| cohesion 12 | identical cohesion 0 | 7–9 |
| final map-gated candidate, cohesion 4 | v45 | 7–9 sandboxed; Big Empty 0–2, every other map 1–1 |

The full sandbox portfolio completed with no invalid actions. Candidate maximum
runtime was 36.7M points on Schooltime against the 100M limit. On Queen as team
A, the candidate survived to round 417 rather than reproducing the round-45
elimination, but still lost; as team B it won at round 500.

## Decision

Keep v45 active. Checkpoint v48 as an experiment: its population logic fixes the
missing last-survivor mode and cohesion 4 wins its isolated comparison, but the
combined portfolio has not earned promotion.
