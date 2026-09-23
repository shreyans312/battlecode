# v43 sprint shield — unpromoted

Separate from the v42 portal branch. Control remains v41, submission3116.

FACT: Heisenberg replay86094 (our team B) has 94 friendly head deaths: 83 caused by enemy sprints of 2–4 steps, five by enemy single moves, six by our own initiated trades. Of 88 enemy-initiated head kills, 80 attackers were inside the victim's local 7x7 window at its previous turn. This supports testing visible sprint reach, not simply increasing our own kamikaze rate.

Prototype: once per turn for length>=8, enumerate legal visible enemy paths of up to four steps with no reversals, fixed occupied tiles, observed pearls and an affordability lower bound from visible enemy segments. Prefer moves outside those paths; try an affordable escape sprint if all ordinary choices are threatened. This is an incomplete threat subset: unseen cells, portals and vacating bodies are not predicted. An observed attack opportunity is not a prediction that the opponent will take it.

Local `bots/sprint_hunter` is a purpose-built adversary, NOT Heisenberg's private code: baseline economy plus verified 2–4 step head kills by short spare workers. It disables our shield. No pursuit sprint without a reachable kill. Native build only; its include refers to the shared source one directory above.

## Results, Big Empty, both colors

| Candidate vs local hunter | Record | Longest A-color | Longest B-color |
| --- | --- | --- | --- |
| v41 control | 0–2 | 63–63 (total loss) | 52–71 |
| Hard sprint shield | 1–1 | 52–66 | 79–57 |
| Shield without added emergency splitting | 0–2 | 65–66 | 57–75 |

The hard shield reaches 63/59 living snakes and spends 350/376 sprint segments, versus control43/49 and62/55. Treating every possible sprint as a hard obstacle fragments banked scorers through the existing emergency-split path. The second variant avoids that new fragmentation, but still loses both colors and spends length evading. It is not a demonstrated improvement.

Hard shield vs v41 on nine official maps: 9–9, including BOTH Big Empty losses. Actual judge build vs v36 on Big Empty also loses both colors; no invalid actions. Do not activate either shield merely because some head deaths decline. UBSan/assertions pass after fixtures cover sprint range, kelp/body occlusion, clearing stale threat, and an affordable evasive route.

Next experiment: cost-sensitive *one-step* evasion for valuable scorers before paying for a sprint. Separate long-distance potential threats from immediate reachable kills; do not convert an uncertain threat into unconditional splitting. Promotion requires beating the hunter in both colors, no Big Empty regression against v41, portfolio checks and then unranked Heisenberg comparison. Runtime and raw results are under `/private/tmp/bc-v43-*`.

Rules: [movement](https://game.battlecode.au/docs/movement), [execution order](https://game.battlecode.au/docs/execution-order). No upload or manually requested ranked games during this experiment.
