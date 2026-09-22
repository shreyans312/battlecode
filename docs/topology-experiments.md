# Local topology experiment

## Mechanic audit

- **FACT:** splitting partitions the dragon's existing body; it does not add occupied tiles. The child head is the old tail. Therefore a split cannot itself create a graph articulation point.
- **DEDUCTION:** splitting can still place two independent heads in different basins already separated by kelp or bodies.
- **HYPOTHESIS:** local Voronoi pearl ownership can reduce duplicated collection, and a short worker occupying a cut tile can trap a longer enemy.
- **UNKNOWN:** a 7x7 component touching the vision boundary may reconnect outside vision, so it is not a verified trap.

The prototype used two isolated mechanisms: friendly heads deferred pearls that were geometrically closer to another friendly head, and length-2/3 workers could occupy an adjacent tile only when blocking it reduced a longer visible enemy to a bounded component of at most six visible tiles. No dependency or helper change was added. The graph scan was bounded by the 49 visible tiles.

Relevant research model: [Path Disruption Games](https://www.microsoft.com/en-us/research/publication/path-disruption-games/) studies agents occupying checkpoint nodes and cut sets to block paths. Its graph abstraction is applicable; its payoff model is not assumed to match Battlecode.

## Results

Official CLI, eight bundled maps, both colours, 16 games per pairing:

| Candidate | Opponent | Result | Decision |
| --- | --- | ---: | --- |
| frozen v11 | frozen v11 | 8-8 | colour-control baseline |
| Voronoi + broad body/terrain trap | frozen v11 | 7-9 | reject combined policy |
| broad body/terrain trap | frozen v11 | 7-9 | reject |
| broad body/terrain trap | v9 | 8-8 | below v11's prior 9-7 |
| broad body/terrain trap | v8 | 12-4 | useful non-transitive matchup signal |
| terrain-present trap | frozen v11 | 8-8 | safe but no improvement |
| terrain-present trap | v9 | 8-8 | no promotion |

The broad trap flipped Big Empty from a control win to a loss: bodies created a temporary cut that was not strategically stable. Requiring visible kelp removed that regression but did not beat v9. Several symmetric pairings deterministically favoured one colour, so the v11-v11 control was necessary.

## Decision

**REJECT** local geometric Voronoi deferral and one-frame articulation occupation from the stable bot. The combined prototype remains at commit `028753d`; candidate source is restored to v11.

At the team's explicit request, combined checkpoint `028753d` was uploaded and activated as experimental server submission v12 `voronoi-traps-v1` (ID 1452) for live validation. This deployment does not change the local promotion decision; v11 (ID 900) is the rollback.

**REVISIT** only with time persistence: require the same choke for multiple observations, predict body release times, and value a block by the enemy scorer's lost reachable area rather than visible component size alone. Promotion threshold: beat v11, v9 and v8 across both colours without worsening Big Empty or total elimination.
