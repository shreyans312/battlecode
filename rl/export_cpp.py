#!/usr/bin/env python3
import json
import sys
from pathlib import Path


def values(name, rows):
    flat = rows if not rows or not isinstance(rows[0], list) else [value for row in rows for value in row]
    body = ",".join(f"{float(value):.9g}f" for value in flat)
    return f"inline constexpr std::array<float, {len(flat)}> {name}={{{body}}};\n"


def main():
    source, target = map(Path, sys.argv[1:3])
    data = json.loads(source.read_text())
    first, second = data["layers"]
    text = "#pragma once\n#include <array>\nnamespace model {\n"
    text += values("W0", first["weight"]) + values("B0", first["bias"])
    text += values("W1", second["weight"]) + values("B1", second["bias"])
    text += "}\n"
    target.write_text(text)


if __name__ == "__main__":
    main()
