# Verified mechanics reference

Verified against the complete official documentation on 2026-09-21. Labels mean exactly: **FACT** is stated by the official docs; **DEDUCTION** follows from facts; **HYPOTHESIS** needs a match; **UNKNOWN** is unresolved.

## Game and score

- **FACT:** A game lasts at most 500 rounds. Dragons take turns in ascending ID order. A team with no living dragons is eliminated and the game ends immediately. If both teams are eliminated in the same round, the result is a draw. Otherwise the round-500 tiebreaks are longest living dragon, then total living team length, then draw. [Structure](https://game.battlecode.au/docs/structure)
- **FACT:** Each team controls at most 64 living dragons. Every dragon runs an independent program instance; program memory is not shared. [Overview](https://game.battlecode.au/docs/overview)
- **DEDUCTION:** Evaluation must compare `(team_alive, longest_living, total_living)` lexicographically. Pearl count, kills, and population are diagnostics, not substitutes.

## Pearls

- **FACT:** Each tile has a visible countdown. It decrements at the start of each round. At zero, a pearl spawns only if the tile contains neither a pearl nor a dragon segment; the countdown is redrawn uniformly from the tile's hidden inclusive `[min_gap,max_gap]` even when spawning fails. `-1` means never. [Pearls](https://game.battlecode.au/docs/pearls)
- **FACT:** Mirrored tiles share a countdown and attempt to spawn together, but occupancy can make only one spawn. [Pearls](https://game.battlecode.au/docs/pearls)
- **FACT:** Moving onto a pearl eats it and prevents the tail from advancing for that step, increasing length by one. [Movement](https://game.battlecode.au/docs/movement)
- **DEDUCTION:** Occupying a zero-countdown tile destroys that spawn opportunity for the entire interval; leaving before zero preserves it.

## Movement, sprint, and collisions

- **FACT:** A standard move is one cardinal step. A dragon must output an action every turn; only the last action command is applied. [Movement](https://game.battlecode.au/docs/movement), [Execution order](https://game.battlecode.au/docs/execution-order)
- **FACT:** Before each step the engine sets the new facing, traverses kelp/portal/open edge, then checks the destination against own body first and other dragons second. The head moves only after collision checks. [Execution order](https://game.battlecode.au/docs/execution-order)
- **FACT:** The current tail is occupied during collision checking even if it would have advanced, so entering it is fatal. Entering another head kills both dragons; another segment kills only the mover. [Movement](https://game.battlecode.au/docs/movement)
- **FACT:** A multi-step move executes step by step. Each step after the first removes one additional tail segment and is checked for affordability before it executes. A fatal step discards later steps and sonar, but prior steps remain. [Execution order](https://game.battlecode.au/docs/execution-order)
- **DEDUCTION:** For a surviving `x`-step sprint that eats `p` pearls, final length is `L + p - (x - 1)`. Immediate length improves only when `p > x - 1`, though position or survival can still justify a non-positive sprint.

## Splitting

- **FACT:** A split is legal only when child length is at least 2, remaining parent length is at least 2, and the team is below its unit limit. An illegal split kills the parent. [Splitting](https://game.battlecode.au/docs/splitting)
- **FACT:** The child is the parent's rear segments reversed, so the old tail becomes its head facing away from the parent. It gets the next unused ID, starts a fresh program with no parent memory, and acts later in the same round. [Splitting](https://game.battlecode.au/docs/splitting)
- **DEDUCTION:** Splitting cannot immediately improve longest length and usually reduces it; it needs evidence of future collection, tactical survival, or deliberate length concentration to justify the primary-score cost.

## Death

- **FACT:** Death causes are kelp, self, other body, head-to-head, and no valid action. Crashes, malformed/no action, illegal split, and unaffordable sprint all produce no valid action. [Death](https://game.battlecode.au/docs/death)
- **FACT:** Starting at the head, every second segment becomes a pearl, so length `L` drops `ceil(L/2)` pearls. [Death](https://game.battlecode.au/docs/death)
- **DEDUCTION:** Perfect friendly reharvesting still loses `floor(L/2)` total length. It can only be strategically attractive when concentrating otherwise-doomed worker value into the designated longest dragon outweighs that loss.

## Vision, topology, kelp, and portals

- **FACT:** Maps are 10-64 tiles in each dimension, toroidal, and symmetric by horizontal reflection, vertical reflection, or 180-degree rotation. Coordinates are absolute with `(0,0)` top-left and positive `y` south. [Game map](https://game.battlecode.au/docs/map-info)
- **FACT:** Vision is the wrapped 7x7 square centred on the head and includes tile coordinates, pearl state/countdown, dragon parts, and four edges. It does not see through portals. [Vision](https://game.battlecode.au/docs/vision)
- **FACT:** Kelp and portals are edges, not tiles. Crossing kelp kills. Portal IDs occur in pairs of the same orientation; portals are double-sided, preserve the side-to-side traversal sense, and hide their exit unless it is ordinarily visible. Sonar passes through portals. [Kelp and portals](https://game.battlecode.au/docs/kelp-and-portals)
- **HYPOTHESIS:** Conservatively avoiding unknown portal exits will outperform blind entry on most maps; this needs portal-specific cross-play because avoidance can also cause traps and lost races.

## Sonar and execution latency

- **FACT:** A surviving dragon can send one unsigned 32-bit value after its action, along its new facing. The ray wraps, passes through portals, stops at kelp or the first living dragon segment, travels at most `width + height`, and can hit the sender or either team. It carries neither sender nor team identity. [Sonar](https://game.battlecode.au/docs/sonar)
- **FACT:** Messages are delivered at the recipient's next turn in send order. A higher-ID recipient can receive later in the same round; a lower-ID recipient receives next round. [Sonar](https://game.battlecode.au/docs/sonar)
- **DEDUCTION:** Sonar is neither confidential nor authenticated. Any protocol must tolerate interception, spoofing, duplicates, and one-round age ambiguity.

## Runtime, memory, helper, and protocol

- **FACT:** Judge budget is 100 million CPU points and 48 MB per dragon per turn, one thread, with 1 s CPU/10 s wall backstops. Exhaustion delivers no action and kills the dragon. C++20 is compiled with Clang 20, `-O2 -msimd128`, libc++, and no third-party libraries. [Timeouts](https://game.battlecode.au/docs/timeouts), [Standard library](https://game.battlecode.au/docs/libraries)
- **FACT:** Each output write costs 2.5 million points plus 4,000 per byte. The C++ helper buffers a whole turn; do not replace that buffering or flush per line. [Timeouts](https://game.battlecode.au/docs/timeouts)
- **FACT:** Wire protocol is version 2.1.0. Init supplies ID, team, map size, and unit limit. Each turn supplies round/facing/length/team count/messages, 49 tiles, visible dragon parts, and edges. Replies end with `ENDTURN`. [Protocol](https://game.battlecode.au/docs/protocol)
- **FACT:** The official helper is editable but already handles wraparound, parsing, output buffering, legal split checking, and all action/debug commands. [Helper](https://game.battlecode.au/docs/helper)
- **FACT (reverified 2026-09-23):** Toolkit 0.3.13 supports C++ `--sandbox` using the judge compiler and reports per-team p50/p99/max points. The older 0.3.6 environment remains Python-only for metering. [Timeouts](https://game.battlecode.au/docs/timeouts)

## Ranked play, submissions, and exposure

- **FACT:** A ranked battle is five random-map games and updates Elo once; an unranked battle runs the selected maps without rating change. Team colour stays fixed throughout a battle. All battles and replays are public. [Game format](https://game.battlecode.au/docs/game-format)
- **FACT:** Autoscrims are ranked five-game series every two hours on the UTC boundary against one of eight nearby teams above/below; any team with an active submission is eligible. [Game format](https://game.battlecode.au/docs/game-format)
- **FACT:** Submission zip limit is 4 MB; at most 12 versions may be uploaded per hour; active versions can be changed without limit; versions cannot be deleted. One active version plays incoming/outgoing battles. [Submitting](https://game.battlecode.au/docs/submitting), [API](https://game.battlecode.au/docs/api)
- **FACT:** Teams may manually start at most 60 games/hour, cannot queue a second battle against the same pending opponent, and public APIs expose leaderboard, teams, recent battles, maps, and queue state. [Game format](https://game.battlecode.au/docs/game-format), [API](https://game.battlecode.au/docs/api)

## Ten consequential deductions

1. **DEDUCTION:** Keeping one dragon alive dominates any amount of dead-team length; survival logic is the first optimization layer.
2. **DEDUCTION:** Once survival is likely, length should preferentially accumulate in a protected scorer because longest precedes team total.
3. **DEDUCTION:** A split trades immediate maximum length for collection bandwidth; automatic equal splitting is misaligned without measured payback before round 500.
4. **DEDUCTION:** Countdown-zero occupancy has an opportunity cost equal to an entire hidden interval, so movement should avoid blocking imminent spawns unless collecting/denying is worth more.
5. **DEDUCTION:** Symmetric countdowns reveal a same-time enemy-side opportunity even when the mirrored tile is unseen.
6. **DEDUCTION:** Lower IDs have movement initiative; higher IDs observe the updated board and have reaction advantage. Tactics must be ID-conditioned.
7. **DEDUCTION:** Same-round child execution makes tactical splitting a two-action sequence, but the child must infer intent from round, ID, geometry, or sonar.
8. **DEDUCTION:** Blind portal traversal converts a known local state into an unknown exit collision; portal memory has unusually high information value.
9. **DEDUCTION:** Sprint pearls offset segment cost exactly one-for-one after the free first step; race value, not raw distance, should decide sprints.
10. **DEDUCTION:** Because sonar has no provenance, coordination should remain advisory and safe under forged messages.

## Five dangerous implementation traps

1. Treating the current tail as free before collision checking.
2. Treating the tile adjacent to a portal as the actual destination.
3. Off-by-one sprint affordability (`steps < current length` before considering earlier pearl growth).
4. Splitting without all three legality checks or assuming children inherit memory.
5. Using local wall time/CLI's total-length summary as proof of judge runtime or lexicographic longest-dragon correctness.
