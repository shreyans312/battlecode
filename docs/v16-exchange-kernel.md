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

## Official validation and rejection

Submission 2359 was tested unranked against 1571-rated Blub Blub Blub on every active public map and lost 1-6. It lost Schooltime 52-315, Big Empty 311-459, Queen Of Spades 0-70, Default 0-175, Default Small 0-94, and Trophy 0-159. It won the new, unseen 32x16 Devil map 143-0 by elimination.

The exchange mechanism changed the intended metric but did not close the economy gap. On Schooltime, friendly head-to-head deaths fell from v15's 338 to 216, while the opponent finished with 64 dragons / longest 24 / total 315 against 18 / 8 / 52. On Default, v16 survived until round 404 and split 46 times versus v15's round 348 and 26 splits, but the opponent split 199 times and eliminated it. V14 was restored as active immediately after this negative result.

**REJECT promotion.** Keep the branch as an exploiter and unknown-map result, not the champion. The next experiment must target the pearl-to-reproduction deficit without undoing the combat gain.

### Rejected sprint follow-up

The existing `greedy_sprint` prototype can never sprint: it requires `steps <= pearls`, while sprint cost is `steps - 1`, and its search stops at the first pearl. A corrected four-step pearl-paid sprint was tested in three placements against v16: before splitting (0-16), for scorers or all workers at the unit cap (6-10), and for inferred scorers only (7-9). All were deleted. Net-zero length is not net-zero opportunity cost when it delays splitting, and v15's inferred scorer role is not rare enough to make the last gate selective.
