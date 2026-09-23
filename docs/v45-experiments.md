# v45 calculated sprint — experiment

Stable control remains v41 (`3609df0`, active submission 3116). No upload or activation was performed.

## Mechanism

The old sprint routine could return a partial pursuit path without reaching an enemy. v45 deletes that behavior. A sprint is emitted only when its final step enters a currently visible enemy head; every prior edge and tile must be visible, non-portal, non-kelp, unoccupied and non-repeating. All visible body segments—including lower-ID bodies—are hard walls. Enemy heads are the only vulnerable terminal tiles. Single-step head trades remain in `worker_attack`; calculated sprint requires at least two steps.

Pearls on the route update affordability step by step. They may enable a longer kill, but are not treated as profit because the attacker dies. The final policy prefers the highest exchange score, then the larger visible target, then the shortest path and fewer consumed pearls. It searches at most six steps inside the 7x7 observation. Currently occupied tails remain blocked even if exact body evolution might vacate them; this is conservative and testable.

Only higher IDs count as future same-round support or competition. The killed target is excluded. Lower IDs already acted, so their effect exists only in current board geometry.

Default low-threshold formula (`SPRINT_POLICY=0`):

`visible_target_length - own_length + 2 * (later_friendly_heads - later_enemy_heads) >= 1`

Only later heads within toroidal distance three of the collision count. Alternative compile-time experiments:

- ratio: `4 * (target_length + 2*later_balance) - 3*own_length >= 0`
- hybrid: target must be at least 75% of own length, then `target-own+later_balance >= 0`

## Controlled results

Nine official maps, both colors against v41:

| Formula/path ordering | Result |
| --- | --- |
| absolute margin, pearls before path length | 11–7 |
| ratio | 9–9 |
| hybrid | 9–9 |
| absolute margin, shortest kill before pearls (final) | 10–8 |

Final shortest-kill policy:

- versus v36: **17–1** (v41 was 16–2)
- versus v15: **15–3** (v41 was 17–1)
- versus v19: **17–1** (same as v41)
- combined historical portfolio: **49–5** (v41 was 50–4)
- versus purpose-built sprint hunter on Big Empty: **1–1** (v41 was 0–2)
- actual judge vs v36: Big Empty 2–0, Schooltime 2–0; no invalid actions; candidate max 36.5M/100M CPU points
- assertions/UBSan cover pearl-funded affordability, lower-ID wall bodies, lower-ID vulnerable heads, higher-ID-only support, occupied routes, and all three formulas

The first margin portfolio run before shortest-path ordering scored 15–3 vs v36, 16–2 vs v15, 17–1 vs v19. Deterministic repeats are not independent samples, and the local hunter is an archetype rather than Heisenberg's private code. v45 is promising but does not clear the champion portfolio gate yet.

Next isolated experiment: static map/path memory for ordinary movement. Do not persist dynamic bodies, enemy positions, pearls or countdowns as obstacles/targets. Sprint remains a one-action calculation; a stale remembered enemy must never trigger a partial sprint.
