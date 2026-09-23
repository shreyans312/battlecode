#!/usr/bin/env python3
"""Download own/public official replays, stripping credentials on redirect."""
import argparse
import json
import urllib.request
from pathlib import Path

from unswbc import api, auth


class PublicRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        redirected = super().redirect_request(req, fp, code, msg, headers, newurl)
        if redirected:
            redirected.remove_header("Authorization")
        return redirected


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("ids", nargs="*", type=int)
    parser.add_argument("--out", type=Path, default=Path("replays/v37-research"))
    parser.add_argument("--maps", action="store_true")
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    key = auth.key()
    if args.maps:
        for m in api.request("maps", key=key):
            path = args.out / f"{m['id']}.map"
            path.write_text(m["mapText"])
            print(m["id"], m["name"], path)
    opener = urllib.request.build_opener(PublicRedirect())
    for match in args.ids:
        req = urllib.request.Request(api.url(f"battles/{match}/replay"),
                                     headers={"Authorization": f"Bearer {key}"})
        with opener.open(req, timeout=120) as reply:
            blob = reply.read()
        (args.out / f"{match}.replay").write_bytes(blob)
        print(match, len(blob), "bytes")
