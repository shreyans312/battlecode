# v46 static path memory — rejected

Base: v45 calculated sprint. No upload or activation.

Each dragon records only static edge types, last-seen rounds, its own visited tiles and one frontier goal. Dynamic bodies are current-turn walls but are never persisted. Pearls, countdowns and enemy positions are not stored. A* routes through known empty edges and abandons an unreachable goal. Split children naturally start fresh.

Results:

- versus v45, nine official maps both colors: **9–9**
- versus v41, same suite: **10–8**, identical aggregate to v45
- generated holdout versus v45: **2–6**
- development stress suite versus v45: **5–3**
- actual judge Schooltime versus v36: **2–0**, actions identical to v45 on this fixed-route map

The persistent frontier goal is the failure mechanism: it can keep a worker committed after the route becomes low value even though the static path remains valid. Do not merge. A sprint remains a single-turn exact search and stores no target. Revisit memory only with a cheap cancellation condition based on fresh opportunity cost, tested in isolation.
