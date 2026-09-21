# Sonar experiments

## Scorer feeding: rejected

Workers on maps at least 32x32 reported a visible pearl unlikely to be their own immediate target. Only the protected scorer followed reports, only when no reachable pearl was currently visible. Reports expired after four rounds and could not override collision or reachable-space checks.

Result versus frozen v9 on eight bundled maps and both colours: **6-10**. It lost both Default and Big Empty games. Zero invalid-action and wall deaths occurred across both teams. Exact current-pearl reports are too stale and can distract the scorer from local countdown routes. **REJECT**; checkpoint the code, then remove it from candidate.

The test4 live sweep motivates scorer concentration but does not validate this mechanism: v9 lost Default with total length 122-69 and Trophy with 143-58, showing that total collection can exceed the opponent while the primary longest-dragon tiebreak still loses.

Next experiment: two-round pearl-target claims. A recipient avoids a claimed visible pearl only when another visible pearl is reachable. Claims never override safety and do not create a remote destination.
