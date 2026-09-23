#!/usr/bin/env python3
"""Symmetric stress fixtures and frozen v41 hold-out maps. Official docs/map-files.

Rotation maps tile (x,y) to (w-1-x,h-1-y), north edge (x,y) to
(w-1-x,-y mod h), and west edge (x,y) to (-x mod w,h-1-y).
"""
import argparse
from pathlib import Path


def generate(name, w, h, gaps, corridors=False, portals=False):
    north = {(x, y): (0, -1) for y in range(h) for x in range(w)}
    west = dict(north)
    if corridors:
        for x in (7, w // 2, w - 7):
            for y in range(h):
                if y not in (3, h - 4):
                    west[x, y] = (1, -1)
    if portals:
        for ident, y in enumerate((h // 2 - 1, h // 2 + 1)):
            north[8, y] = (2, ident)
            north[w - 9, (-y) % h] = (2, ident)
    for (x, y), edge in north.items():
        assert north[w - 1 - x, (-y) % h] == edge
    for (x, y), edge in west.items():
        assert west[(-x) % w, h - 1 - y] == edge
    lines = [f"MAP {w} {h}", "SYMMETRY xy", f"MAP_NAME heldout_{name}", f"TILE_COUNT {w*h}"]
    lines += [f"TILE {x} {y} {gaps[0]} {gaps[1]}" for y in range(h) for x in range(w)]
    lines += [f"EDGE_COUNT {2*w*h}"]
    for y in range(h):
        for row, edges in ((2*y, north), (2*y+1, west)):
            lines += [f"EDGE {row*(w+1)+x} {edges[x,y][0]} {edges[x,y][1]}" for x in range(w)]
    lines += ["DRAGON_COUNT 4"]
    for y in (5, h - 6):
        body = [(x, y) for x in (3, 2, 1)]
        for team in (0, 1):
            coords = body if not team else [(w-1-x, h-1-y) for x, y in body]
            lines.append(f"DRAGON {team} 3 " + " ".join(f"{x} {y}" for x, y in coords))
    return "\n".join(lines + ["END", ""])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("out", type=Path)
    parser.add_argument("--suite", choices=("stress", "holdout"), default="stress")
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    specs = [("sparse", 28, 20, (80, 240), False, False),
             ("dense", 24, 18, (4, 12), False, False),
             ("corridors", 30, 18, (10, 90), True, False),
             ("portals", 36, 20, (20, 100), False, True)]
    if args.suite == "holdout":
        specs = [("new-dense", 32, 22, (7, 19), False, False),
                 ("new-sparse", 40, 26, (90, 270), False, False),
                 ("new-corridor", 30, 26, (15, 65), True, False),
                 ("new-portals", 44, 24, (12, 80), False, True)]
    for name, *spec in specs:
        (args.out / f"{name}.map").write_text(generate(name, *spec))
