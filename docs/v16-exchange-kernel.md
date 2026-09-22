# V16 exchange-rate kernel

## Live evidence

**FACT:** v15 `v15-top-clone` (submission 1993) went 13-23 live despite beating v14 locally. In loss 41537 on Default it split 26 times and was eliminated at round 348; Blub Blub Blub split 139 times and retained 62 dragons with longest 11. In loss 41539 on Schooltime both teams split at similar rates (555-543), but v15 suffered 338 head-to-head deaths versus 188 and finished 19 dragons / longest 10 / total 59 against 60 / 21 / 288.

**DEDUCTION:** the same unconditional worker-trade rule produces opposite outcomes by topology. More equal trades are useful under forced contact but destroy the collection network when escape space exists. V15 also detected late large children but hard-coded `scorer = false`, so they never received its protected movement/pearl policy.

## Isolated change

- A late large split child now activates the existing scorer policy.
- On maps larger than 16x16, length-2/3 workers trade only for a visible two-segment advantage and reject moves an enemy head can answer with a mutual kill.
- On maps at most 16x16, v15's aggressive trade policy remains unchanged because local elimination pressure dominates.

No split schedule, pearl routing, portal routing, sprinting, sonar, map target, or helper behavior changed.

## Results

Every row covers all eight bundled maps in both colours. No run produced a crash, wall death, or no-valid-action death.

| Opponent | Wins | Losses |
| --- | ---: | ---: |
| v15 top clone | 9 | 7 |
| v14 scorer/Voronoi | 16 | 0 |
| v13 traffic safety | 11 | 5 |
| hybrid archetype | 10 | 6 |
| **Portfolio total** | **46** | **18** |

The v15 replication with four games per map was 18-14 and reproduced each result exactly. The rejected always-cautious ablation scored 7-9: 7-5 on maps larger than 16x16 and 0-4 on Arena/Colosseum. That ablation is the evidence for the topology switch, not a promoted candidate.

## Promotion rule

Promote only if an official unranked test against a stronger live opponent does not reproduce v15's collector-collapse pattern. Restore v14 immediately for crashes or elimination caused by malformed actions; retain v15 and v14 as rollback opponents.
