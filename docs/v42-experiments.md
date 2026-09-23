# v42 portal scouts — unpromoted, 2026-09-23

Control: v41 source 3609df0, submission 3116; active remains unchanged.

FACT: own replays 87711 and 87604 (Trauma) tied longest 5–5 and lost total 30–35 / 33–43. In 87711 neither side crossed a portal. At round 300 the viewer shows 122 pearls on the board; our head coverage stops at 264 tiles by round 350. In 82668 our side crossed zero portals versus 130 for the opponent. These observations support an access hypothesis, not proof that every unused portal is profitable.

FACT: `strategic_portal` refuses UNKNOWN maps and most planners treat portals as impassable. Trauma and Stronghold classify UNKNOWN. Existing fixed-map routes remain part of the control.

## Two native experiments, nine official maps in both colors

- Broad adjacent scouting: spare length<=3 workers may cross on any map, before round 400, cooldown 16. 9–9 vs v41. Trauma wins both colors (longest 14–3 / 13–5; total 70–34 / 86–38; successful crossings 47 / 45 vs zero); Trophy and Schooltime lose both colors. Rejected as a general release.
- Conditional ID cohort (`dd1c26b`): roughly one quarter of IDs, length<=3, team>=4, revisiting a tile, no visible pearl/near-term spawn/enemy, before round 400, two scouting crossings per instance, cooldown 16. Reuses harvest A* to approach a visible portal. 9–9 vs v41. Trauma 1–1 (7–6, total29–33; 6–6, total34–38), Stronghold 0–2, Queen 2–0. Not promoted. A deterministic ID cohort is NOT an exact global count; deaths and fresh children change its composition. Existing strategic and emergency portal actions are outside this new scout budget.

Hypothesis: strict local-idle conditions plus a tiny cohort undersupply exploration. Broad scouting proves that access can unlock Trauma growth but has unacceptable cross-map regressions. Next: separate unfamiliar-map exploration from established portal-route policies, compare a larger cohort with the same crossing budget, and test visible paired-exit occupancy before considering promotion. No changes to the lexicographic scoring objective.

Local results: `/private/tmp/bc-v42-v41` and `/private/tmp/bc-v42-scout-v41`; binaries `/private/tmp/bc-v42-portal` and `/private/tmp/bc-v42-scout`. Command: `../.venv/bin/python tools/bench.py CANDIDATE /private/tmp/bc-v41-control --cli /private/tmp/bc-judge-v37/bin/unswbc --maps-dir bots/maps/official --metrics-dir OUTPUT`. Assertions: compile/run `tools/tactics_check.cpp`.

## Independent Heisenberg diagnosis

FACT: replay 86094, our side B, submission3116 vs2863. Final longest41–67, total325–1036, population14–52. Of 94 friendly head-collision deaths, enemy moves of 2 / 3 / 4 steps caused 29 / 35 / 19 respectively; enemy one-step attacks caused5, our own attacks6. The opponent initiated88 enemy head trades; we initiated6. The present one-step threat check cannot model these sprint attacks. Test a separate long-dragon sprint-defense variant against a scripted sprint hunter, without combining portal changes. A short search of visible paths is only a threat approximation: unseen paths, vacating bodies, and portal exits remain uncertain.

Sources: own authenticated replays listed above; [movement](https://game.battlecode.au/docs/movement), [execution order](https://game.battlecode.au/docs/execution-order), [portal rules](https://game.battlecode.au/docs/kelp-and-portals). No ranked games or uploads requested during this experiment.
