# V12 live replay review

## Evidence

Submission v12 `voronoi-traps-v1` played unranked battle 27601 against 1624-rated Peanut Butter and won the series 5-3.

- **Default Small, loss by elimination at round 120:** final total length 0-45. Dragon 0 split at rounds 77, 80 and 90, then died head-on at 106. The team had no protected scorer on a 16x16 map.
- **Queen Of Spades, round-500 loss:** nine dragons, longest 3 and total 23 versus 16 dragons, longest 4 and total 40. The 25x35 map did not pass the 32x32 scorer gate.
- **Schooltime, round-500 loss:** 64 dragons and total length 165 versus 38 and 104, but longest living dragon 5 versus 6. We won collection and lost the primary longest-dragon objective.

V12 then lost ranked battle 28973 to 1571-rated WeHaveQuizzes 2-3. The Big Empty loss again had higher friendly total length, 564 versus 530, but lost the lexicographic result; Default and Queen Of Spades ended with friendly total length zero. This independently supports the distribution-versus-scorer diagnosis while showing that elimination remains a separate unresolved failure mode.

**DEDUCTION:** local Voronoi ownership is useful for workers but wrong for the protected scorer. The scorer yielded visible pearls to closer workers, converting length into team distribution rather than the lexicographic tiebreak.

## Controlled changes

| Variant | Test | Result | Decision |
| --- | --- | ---: | --- |
| Protected scorer never yields a pearl under Voronoi | 16 games each vs v11/v9/v8 | 9-7 / 9-7 / 11-5 | **PROMOTE** |
| Lower scorer gate from 32x32 to 25x25 | Queen and Trophy, both colours | 0-4 | **REJECT** |
| Lower gate plus avoid enemy-contestable next tiles | Queen and Trophy, both colours | 0-4 | **REJECT** |
| Existing large-map scorer avoids enemy-contestable next tiles | 16 games vs scorer-priority checkpoint | 7-9 | **REJECT** |

The widened gate produced a lone scorer that opponents eventually surrounded. Head-on avoidance delayed some deaths but made the scorer predictable and worsened Big Empty. Both experiments were removed.

## V13

V13 keeps the active v12 worker Voronoi and bounded choke prototype, but protected scorers ignore friendly Voronoi deferral and retain first choice of visible pearls. No split threshold, worker targeting, trap, sonar, portal or exploration rule changed. The self-check covers worker yielding and scorer priority. Portfolio result: **29-19**, with zero invalid actions and zero wall deaths.

Server submission: v13 `scorer-priority-voronoi-v1` (ID 1607), activated 22 September 2026. V12 (ID 1452) and v11 (ID 900) remain rollback points.
