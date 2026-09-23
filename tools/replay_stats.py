#!/usr/bin/env python3
"""Exact final scores and causal timelines from official packed replays.

Install reader: ../.venv/bin/python -m pip install pycapnp
Body updates follow the official viewer: prepend head, truncate through tail.
"""
import argparse
import json
import gzip
from collections import Counter
from pathlib import Path

import capnp

SCHEMA = capnp.load(str(Path(__file__).with_name("replay.capnp")))


def summarize(blob):
    if blob.startswith(b"\x1f\x8b"):
        blob = gzip.decompress(blob)
    replay = SCHEMA.Replay.from_bytes_packed(blob, traversal_limit_in_words=128 * 1024 * 1024)
    bodies, teams = {}, {}
    width, height = map(int, replay.map.splitlines()[0].split()[1:])
    portal_edges = {int(parts[1]) for line in replay.map.splitlines()
                    if (parts := line.split()) and parts[0] == "EDGE" and parts[2] == "2"}

    def portal_at(p, direction):
        x, y = p
        if direction == "south": y = (y + 1) % height
        if direction == "east": x = (x + 1) % width
        row = 2 * y + int(direction in ("east", "west"))
        return row * (width + 1) + x in portal_edges

    portal_crossings = Counter()
    for line in replay.map.splitlines():
        if not line.startswith("DRAGON "):
            continue
        _, team, length, *coords = line.split()
        ident = len(bodies)
        teams[ident] = "AB"[int(team)]
        bodies[ident] = list(zip(map(int, coords[::2]), map(int, coords[1::2])))
        assert len(bodies[ident]) == int(length)
    deaths = {s: Counter() for s in "AB"}
    head_contacts = {s: Counter() for s in "AB"}
    indicators = {s: Counter() for s in "AB"}
    splits = Counter()
    visited = {s: set() for s in "AB"}
    pearls = Counter()
    pearl_sources = {s: Counter() for s in "AB"}
    pearl_origin = {}
    death_team = None
    sprint_steps = Counter()
    timelines, important_deaths = [], []
    round_num = 0
    actor, step = None, 0

    def standings():
        return {s: {"count": sum(teams[i] == s for i in bodies),
                    "longest": max((len(b) for i, b in bodies.items() if teams[i] == s), default=0),
                    "total": sum(len(b) for i, b in bodies.items() if teams[i] == s)} for s in "AB"}

    for event in replay.events:
        kind = event.which()
        e = getattr(event, kind)
        if kind == "roundStart":
            death_team = None
            if e.round % 50 == 0:
                timelines.append({"round": e.round, **standings(), "coverage": {s: len(visited[s]) for s in "AB"}, "pearls": dict(pearls)})
            round_num = e.round
        elif kind == "turnStart":
            actor, step = e.id, 0
            death_team = None
        elif kind == "tileChange":
            p = (e.tile.x, e.tile.y)
            if e.pearl:
                pearl_origin[p] = death_team or "spawn"
            else:
                origin = pearl_origin.pop(p, "initial")
                if actor is not None:
                    team = teams[actor]
                    source = "friendly_drop" if origin == team else "enemy_drop" if origin in "AB" else origin
                    pearl_sources[team][source] += 1
        elif kind == "dragonUpdate":
            if actor is None:  # Initial placement repeats the map's head/tail.
                continue
            if e.id not in bodies:
                raise ValueError(f"update for unknown dragon {e.id}")
            b = bodies[e.id]
            old_length = len(b)
            portal_crossings[teams[e.id]] += portal_at(b[0], str(e.facing))
            b.insert(0, (e.head.x, e.head.y))
            tail = (e.tail.x, e.tail.y)
            while len(b) > 1 and b[-1] != tail:
                b.pop()
            if step:
                sprint_steps[teams[e.id]] += 1
            pearls[teams[e.id]] += len(b) - old_length + int(step > 0)
            visited[teams[e.id]].add((e.head.x, e.head.y))
            step += 1
        elif kind == "dragonSplit":
            bodies[e.parentId] = [(p.x, p.y) for p in e.parentBody]
            bodies[e.childId] = [(p.x, p.y) for p in e.childBody]
            teams[e.childId] = str(e.team).upper()
            splits[teams[e.childId]] += 1
        elif kind == "dragonDeath":
            team = teams[e.id]
            death_team = team
            deaths[team][str(e.reason)] += 1
            if str(e.reason) == "head" and e.id != actor:
                initiator = teams[actor]
                head_contacts[initiator]["friendly" if team == initiator else "enemy"] += 1
            length = len(bodies[e.id])
            if length >= 8 or len(bodies) <= 4:
                important_deaths.append({"round": round_num, "id": e.id, "team": team,
                    "length": length, "cause": str(e.reason), "acting_dragon": actor})
            del bodies[e.id]
        elif kind == "dragonIndicator":
            indicators[teams[e.id]][e.text.split(" ")[0]] += 1
    final = standings()
    for team in "AB":
        assert sum(pearl_sources[team].values()) == pearls[team], (team, pearl_sources, pearls)
    # This independent reconstruction must match the official result exactly.
    for s in "AB":
        official = getattr(replay.result, s.lower())
        assert final[s] == {"count": official.count, "longest": official.longest, "total": official.total}, (s, final[s], official)
    score = lambda s: (final[s]["count"] > 0, final[s]["longest"], final[s]["total"])
    winner = str(replay.result.winner).upper() if replay.result.which() == "winner" else None
    expected = "A" if score("A") > score("B") else "B" if score("B") > score("A") else None
    assert winner == expected, (winner, final)
    return {"winner": winner, "rounds": round_num + 1, "final": final,
            "deaths": deaths, "splits": splits, "sprint_steps_paid": sprint_steps, "pearls": pearls,
            "portal_crossings": portal_crossings,
            "head_contacts_initiated": head_contacts,
            "pearl_sources": pearl_sources,
            "indicators": indicators, "timeline": timelines, "important_deaths": important_deaths}


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("replays", nargs="+", type=Path)
    args = parser.parse_args()
    for path in args.replays:
        print(json.dumps({"replay": str(path), **summarize(path.read_bytes())}, indent=2))
