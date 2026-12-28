"""Monte Carlo replays of a co-sited standby on recorded flood timing (day and night density as recorded).

    python3 tools/standby/montecarlo.py copies.csv /tmp/standby_replay [weeks]
    AMP=0.15 EXTRA="ratio=70" python3 tools/standby/montecarlo.py copies.csv /tmp/standby_replay 30

copies.csv from export_copies.py (only its times are used); the binary from standby_replay.cpp.
Each flood is heard first from another sender; the primary relays it with probability p(t) 0.5-2.5 s later.
p(t) = p0 + AMP sin(2 pi t / day) (AMP default 0.1) (traffic mix drifting through the day), clamped to [0.05, 0.98].
An outage (6 h, primary relays nothing; or 'deaf': relays p0/3) starts at a random time on day 3-6.
Reports false takeovers (outside the outage) and detection delay, over seeds."""
import math, random, subprocess, sys, statistics

copies = sys.argv[1]; binary = sys.argv[2]
times = []
seen = set()
for line in open(copies):
    t, h = line.split(',')[:2]
    if h not in seen:
        seen.add(h); times.append(int(t))
times.sort()
t0 = times[0]
DAY = 86400000
import os
AMP = float(os.environ.get("AMP", "0.1"))

def run(p0, kind, seed):
    r = random.Random(seed)
    out_start = t0 + int((2 + r.random() * 3) * DAY)
    out_end = out_start + 6 * 3600000
    lines = []
    for i, t in enumerate(times):
        h = "%016X" % (seed * 10_000_000 + i)
        lines.append((t, f"{t},{h},0,2,6E01\n"))
        p = min(0.98, max(0.05, p0 + AMP * math.sin(2 * math.pi * (t - t0) / DAY)))
        if out_start <= t < out_end:
            p = 0.0 if kind == "dead" else p0 / 3
        if r.random() < p:
            tr = t + int(r.uniform(500, 2500))
            lines.append((tr, f"{tr},{h},0,2,6E01F7C3\n"))
    lines.sort()
    res = subprocess.run([binary, "F7C3E100"] + os.environ.get("EXTRA", "").split(), input="".join(l for _, l in lines), capture_output=True, text=True).stdout
    false_takeovers = 0; delay = None; back = None
    for ln in res.splitlines():
        ln = ln.strip()
        if not ln.startswith(("+", "-")) or "h " not in ln:
            continue
        hrs = float(ln.split("h")[0]); t = t0 + hrs * 3600000
        if "ACTIVE" in ln:
            if out_start <= t < out_end + 600000 and delay is None:
                delay = (t - out_start) / 60000
            elif not (out_start <= t < out_end):
                false_takeovers += 1
        elif "STANDBY" in ln and t >= out_end and back is None and delay is not None:
            back = (t - out_end) / 60000
    return false_takeovers, delay, back

import os
SEEDS = int(sys.argv[3]) if len(sys.argv) > 3 else 10
for kind in ("dead", "deaf"):
    for p0 in (0.3, 0.5, 0.8):
        fts = []; delays = []; missed = 0; backs = []
        for s in range(SEEDS):
            ft, d, b = run(p0, kind, s + 1)
            fts.append(ft)
            if d is None: missed += 1
            else: delays.append(d)
            if b is not None: backs.append(b)
        med = f"{statistics.median(delays):6.1f}" if delays else "     -"
        mx = f"{max(delays):6.1f}" if delays else "     -"
        print(f"{kind} p0={p0}: false takeovers {sum(fts)} in {SEEDS} weeks; outage missed {missed}/{SEEDS}; "
              f"detect median {med} min, max {mx} min; stood down after {statistics.median(backs) if backs else float('nan'):.0f} min")
