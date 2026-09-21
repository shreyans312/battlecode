# v8 loss review and risk/sonar experiment

## Server replay evidence

Downloaded replays are in `replays/v8-losses/` (ignored by Git). All three are submission 742, v8 `mixed-worker-trades-v1`, versus vom. Observations below come from the official replay visualiser, not from local simulation.

| Replay | Observation | Implication |
| --- | --- | --- |
| [Queen of Spades 13159](https://game.battlecode.au/visualiser?match=13159) | **FACT:** round 500 longest 3–3, total 14–33, living dragons 5–12. Our initial dragon 2 repeatedly follows an eight-tile loop early in the game. | **HYPOTHESIS:** repetitive routing wastes collection opportunities; indiscriminate aggression alone does not fix this. |
| [Trophy 13160](https://game.battlecode.au/visualiser?match=13160) | **FACT:** round 50 total 11–29; round 100 total 21–58 and population 8–17; round 150 total 11–92 and population 5–30. Eliminated at 183. | **DEDUCTION:** the economy/population deficit precedes final elimination. **UNKNOWN:** which earliest individual move caused the deficit. |
| [Default Small 13162](https://game.battlecode.au/visualiser?match=13162) | **FACT:** round 30 total 11–10, population 4–5; round 60 total 8–18, population 3–8; eliminated at 87. | **HYPOTHESIS:** collector attrition and congestion matter more here than simply initial collection speed. |

Three competing explanations: (1) too few profitable attacks, (2) stale/looping pearl routes, (3) splitting and congestion destroy productive collectors. The replays do **not** establish that insufficient risk is the only cause. Discriminating evidence is an isolated attack ablation, an isolated routing/communication ablation, and tracking each team's collector deaths. Do not infer teams from arbitrary child ID parity.

## Isolated implementations

- **Attack extension:** a length-3 worker may take a two-step sprint through a verified empty non-portal tile into a currently visible enemy head with at least three visible segments. Sequential sprint execution prevents an intervening enemy move. It knowingly trades the worker and one sprint segment for the enemy. Protected scorers and the team's last dragon never use it. Existing one-step v8 attacks remain.
- **Pearl sonar:** report one visible pearl every fourth staggered round, encoded with team marker, truncated sender ID, round and coordinates. Accept reports for at most eight rounds. Ignore self, wrong-marker, future, out-of-map and locally disproven reports. Duplicates do not extend expiry. Reports affect routing only when no reachable visible pearl exists; occupied tiles, kelp and the existing reachable-space gate remain hard constraints.
- **Security limitation:** a team marker is not authentication. Enemies can spoof routing hints. Sender ID modulo 128 can also discard an ally's message. No relaying, no attack authorization and no safety decisions depend on sonar.
- **Coordination limitation:** multiple collectors may follow the same report; the sender may consume it first. Congestion or stale-target pursuit can outweigh visibility gains. This is an experiment, not a proven protocol.

Frozen v8: commit `11fa2b2`. Attack-only: `1c586f0`. Attack + sonar: `2569394`. Sonar-only: `2569394` compiled with `DISABLE_SPRINT_ATTACK`. Use `DISABLE_PEARL_SONAR` to disable communication for the reciprocal ablation. All checks live under `STRATEGY_SELF_TEST` in `bots/candidate/main.cpp`.

Validation: optimized normal and no-sprint self-checks passed; final undefined-behaviour-sanitized self-check passed; benchmark parser self-check passed. An address-sanitized check stalled without diagnostics and was interrupted, so it is **not** counted as a pass.

## Initial local results

One game per map and starting colour against frozen v8; eight bundled maps, 16 games per variant. These are development maps, **not** independent/withheld statistical evidence. Win/loss uses the official engine's outcome, not summed-length proxy scores.

| Map | Attack-only A/B | Attack + sonar A/B | Sonar-only A/B | Combined + relaxed space A/B |
| --- | --- | --- | --- | --- |
| Colosseum | W/L | W/L | W/L | L/W |
| Arena | L/W | L/W | L/W | W/L |
| Big Empty | W/W | L/W | L/W | W/L |
| Default | L/W | W/W | W/W | W/L |
| Default Small | L/W | L/L | L/L | W/L |
| Queen of Spades | L/W | L/W | L/W | W/W |
| Schooltime | L/L | W/W | L/W | L/L |
| Trophy | L/W | L/W | W/W | L/W |
| Total | **8–8** | **9–7** | **9–7** | **8–8** |

All 64 games completed without invalid-action deaths or wall deaths (counts across both teams). Other collision deaths remain. Attack-only is neutral overall; combined and sonar-only have a Default Small regression. No result justifies promotion. Judge CPU points are **UNKNOWN**: native local C++ is not sandbox-metered. No new submission or activation was performed for this experiment.

The fourth variant admits routes with at least `min(best_visible_space, own_length + 2)` reachable cells for non-scorer workers of length at most three with another teammate alive. It still refuses immediately occupied/kelp/portal moves. It improved Queen but regressed Schooltime and had no net gain: **REJECT**, checkpointed at `f952935` and reverted from candidate. It does not repair the underlying route memory problem.

An additional debug game on Schooltime against v7 completed 500 rounds in 6.4 seconds of whole-match wall time and won as A. It logged 2,883 outgoing sonar lines, 4,111 turns with a stored pearl hint, and 62 worker-trade indicators. Stored-hint turns are **not** distinct receipts or proof of beneficial action changes. This verifies live protocol use, not causality or judge CPU margin. Replay: `replays/risk-sonar-schooltime.replay`.

Decision: preserve risk + sonar as an experimental candidate; retain v7 local champion and v8 deployed bot. Do not promote on a bare 9/16 against one opponent. Next highest-information test is a single anti-loop memory change, followed by routing claims/expiry calibration to reduce duplicate collectors. Evaluate the resulting bot against the historical portfolio and withheld maps before deployment. The pattern supports better collection decisions as strongly as greater aggression; it does not establish that either mechanism alone beats vom.
