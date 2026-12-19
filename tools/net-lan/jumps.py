#!/usr/bin/env python3
"""How smoothly one machine's OPENBG_NET_TRACE moves each fighter: per frame, the change of its
step (the second difference of its place, so steady walking or falling counts as nothing and a
snap counts once per frame it lasts), counted over 10, 25 and 50 units, per minute of fight. Both
the simulated place and the drawn one (the trace's last three numbers: the place plus the
correction smoothing's offset; traces without them count the simulated place twice).

    jumps.py client.trace [more.trace ...]
"""
import math
import sys

LIMITS = (10, 25, 50)


def load(path):
    """Per slot: (name, [(frame, sim xyz, drawn xyz)])."""
    out = {}
    with open(path) as f:
        for line in f:
            line = line.rstrip("\n").partition(" #")[0]
            parts = line.split(" | ")
            head = parts[0].split()
            if len(head) < 3:
                continue
            frame = int(head[0])
            for p in parts[1:]:
                v = p.split()
                if len(v) < 7:
                    continue
                sim = (float(v[2]), float(v[3]), float(v[4]))
                drawn = (float(v[8]), float(v[9]), float(v[10])) if len(v) > 10 else sim
                name, rows = out.setdefault(int(v[0]), (v[1], []))
                rows.append((frame, sim, drawn))
    return out


def jerks(rows, k):
    """Second differences of consecutive frames' places (a gap in frames starts over)."""
    out = []
    for a, b, c in zip(rows, rows[1:], rows[2:]):
        if b[0] != a[0] + 1 or c[0] != b[0] + 1:
            continue
        d = [c[k][i] - 2 * b[k][i] + a[k][i] for i in range(3)]
        n = math.sqrt(sum(x * x for x in d))
        if n < 500:  # a respawn or a new round is not a stutter
            out.append(n)
    return out


def main(paths):
    for path in paths:
        print(f"== {path}")
        for slot, (name, rows) in sorted(load(path).items()):
            minutes = max(len(rows), 1) / 50.0 / 60.0
            for label, k in (("simulated", 1), ("drawn", 2)):
                j = jerks(rows, k)
                counts = "  ".join(f">{lim}: {sum(1 for x in j if x > lim) / minutes:6.1f}/min" for lim in LIMITS)
                mean = sum(j) / len(j) if j else 0.0
                print(f"slot {slot} {name:12s} {label:9s} {counts}   mean {mean:5.2f}  max {max(j) if j else 0:6.1f}  ({len(rows)} frames)")


if __name__ == "__main__":
    if len(sys.argv) < 2:
        print(__doc__)
        sys.exit(2)
    main(sys.argv[1:])
