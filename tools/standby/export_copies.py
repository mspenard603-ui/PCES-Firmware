#!/usr/bin/env python3
"""Flood copies from an openhop_repeater packet database, as input for standby_replay.

    python3 tools/standby/export_copies.py packets.db > copies.csv
    python3 tools/standby/export_copies.py packets.db --candidates     # relays heard most, to pick a primary
    python3 tools/standby/export_copies.py packets.db --days 7 | gzip > copies.csv.gz   # the last 7 days only

Reads the daemon's `packets` table (one row per copy received: timestamp, packet_hash, route, type,
original_path as a JSON list of hex hops). Floods only (route 0 = scoped, 1 = unscoped), TRACE left out.
Copy a live database with SQLite's backup (sqlite3 db ".backup copy.db"), not a file copy.
Output: t_ms,packet_hash,scoped,hop_width,path_hex (see standby_replay.cpp).
"""

import argparse
import collections
import json
import sqlite3
import sys
import time

ROUTE_TRANSPORT_FLOOD = 0
ROUTE_FLOOD = 1
PAYLOAD_TRACE = 9
CANDIDATES_LISTED = 20


def copies(db_path, days=0):
    """Yields (t_ms, packet_hash, scoped, width, hops) per flood copy, oldest first; the last *days* days
    only when days > 0."""
    db = sqlite3.connect(f"file:{db_path}?mode=ro", uri=True)
    since = time.time() - days * 86400 if days > 0 else 0
    rows = db.execute(
        "SELECT timestamp, packet_hash, route, type, original_path FROM packets "
        "WHERE route IN (?, ?) AND type != ? AND packet_hash IS NOT NULL AND timestamp >= ? ORDER BY timestamp",
        (ROUTE_TRANSPORT_FLOOD, ROUTE_FLOOD, PAYLOAD_TRACE, since))
    for timestamp, packet_hash, route, _type, original_path in rows:
        hops = json.loads(original_path) if original_path else []
        hops = [str(h).upper() for h in hops]
        widths = {len(h) for h in hops}
        if len(widths) > 1 or any(len(h) % 2 for h in hops):
            continue   # mixed or odd hop widths: not a path as received
        width = widths.pop() // 2 if widths else 1
        yield int(float(timestamp) * 1000), str(packet_hash).upper(), route == ROUTE_TRANSPORT_FLOOD, width, hops


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("db")
    parser.add_argument("--candidates", action="store_true",
                        help="list the relays heard sending the most copies (last hop), 2-byte hops and wider")
    parser.add_argument("--days", type=float, default=0, help="only the last DAYS days (default: everything)")
    args = parser.parse_args()

    if args.candidates:
        senders = collections.Counter()
        for _t, _h, _scoped, width, hops in copies(args.db, args.days):
            if hops and width >= 2:
                senders[hops[-1]] += 1
        for hop, count in senders.most_common(CANDIDATES_LISTED):
            print(f"{hop}  {count} copies")
        return

    out = sys.stdout
    for t_ms, packet_hash, scoped, width, hops in copies(args.db, args.days):
        out.write(f"{t_ms},{packet_hash},{1 if scoped else 0},{width},{''.join(hops)}\n")


if __name__ == "__main__":
    main()
