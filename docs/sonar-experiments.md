# Sonar experiments

## Scorer feeding: rejected

Workers on maps at least 32x32 reported a visible pearl unlikely to be their own immediate target. Only the protected scorer followed reports, only when no reachable pearl was currently visible. Reports expired after four rounds and could not override collision or reachable-space checks.

Result versus frozen v9 on eight bundled maps and both colours: **6-10**. It lost both Default and Big Empty games. Zero invalid-action and wall deaths occurred across both teams. Exact current-pearl reports are too stale and can distract the scorer from local countdown routes. **REJECT**; checkpoint the code, then remove it from candidate.

The test4 live sweep motivates scorer concentration but does not validate this mechanism: v9 lost Default with total length 122-69 and Trophy with 143-58, showing that total collection can exceed the opponent while the primary longest-dragon tiebreak still loses.

Next experiment: two-round pearl-target claims. A recipient avoids a claimed visible pearl only when another visible pearl is reachable. Claims never override safety and do not create a remote destination.

## Directional pearl claims: promoted candidate

A moving collector sends the coordinate of the visible pearl selected by its existing BFS. The first dragon intercepted by sonar holds the claim for at most two rounds. If that recipient currently sees the claimed pearl and a different reachable pearl, it takes the alternative; if the claimed pearl is the only reachable one, it still takes it. Unseen claims do not create remote routing targets. Attack, split and portal actions send no claim.

This fits sonar's mechanics better than global broadcasts: delivery to the first body along the sender's new facing makes it a local congestion signal. It cannot override body, kelp, portal or maximal-visible-space gates. Workers and scorers use the same rule. Wrong marker, self, future/stale, out-of-map and locally consumed messages are ignored. The team marker is not authentication; a forged claim can cause a two-round local pearl-choice change only when another visible pearl exists.

| Opponent | W-L | Notes |
| --- | ---: | --- |
| Frozen v9 portal-frontier | **9-7** | Queen 2-0; overall A side 2-6, B side 7-1 |
| Frozen v8 worker trades | **9-7** | A side 4-4, B side 5-3 |
| v7 local champion | **14-2** | Both Default Small games lost |
| Portfolio total | **32-16** | Zero invalid-action/wall deaths across both teams |

This clears the current bot but is a modest improvement, not proof against the live meta. The v9 comparison has strong colour asymmetry, important because a ranked series keeps one colour. Full rows are in `docs/results/target-claims-*.csv`.

A debug Default match against v9 emitted 679 sonar lines and recorded 137 turns whose recipient held a claim, then completed at round 500. This verifies transmission and reception, not that every received claim changed the chosen move. Replay: `replays/target-claims-default.replay`.

Optimized and UBSan self-checks passed for encoding, expiry, validation, alternative selection and the only-pearl fallback. The official local engine accepted combined movement and sonar output. Native C++ does not expose judge CPU points.

Uploaded as submission 900, v11 `directional-claims-v1`, and verified active. A concurrent v10 `hybrid-split-portal-v1` belongs to separate team work and was left untouched.
