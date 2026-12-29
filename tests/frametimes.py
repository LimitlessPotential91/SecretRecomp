"""Summarise a contiguous gameplay window in a SecretRecomp performance CSV."""
import argparse
import csv
import math
from pathlib import Path
import statistics


def summary(intervals, target):
    if not intervals or any(not math.isfinite(x) or x <= 0 for x in intervals):
        raise ValueError("Expected positive finite frame times")
    slowest = sorted(intervals, reverse=True)

    def low(fraction):
        return 1000 / statistics.mean(slowest[:math.ceil(len(intervals) * fraction)])

    stutters = sum(ms >= 1500 / target for ms in intervals)
    return dict(n=len(intervals), mean=statistics.mean(intervals), sd=statistics.pstdev(intervals),
                p99=slowest[len(intervals) // 100], worst=slowest[0], low1=low(.01), low01=low(.001),
                stutters=stutters, per_min=60000 * stutters / sum(intervals))


def gameplay(rows, skip, count):
    # stage_frame runs at the screen copy, before gx_present sets the
    # scene name for that picture. Include the whole first draw by default.
    start = next((i for i, r in enumerate(rows) if r["scene"] == "Gameplay or 3D scene"), None)
    if start is None:
        raise ValueError("No gameplay in this log")
    end = start
    while end < len(rows) and rows[end]["scene"] == "Gameplay or 3D scene":
        end += 1
    sample = rows[max(0, start - 1) + skip:end - 1]
    if count and len(sample) < count:
        raise ValueError(f"Only {len(sample)} consecutive game intervals available")
    return sample[:count or None]


def displays(rows):
    # A repeated picture still counts toward host FPS. Combine those
    # intervals for the separate series of fresh picture selections.
    host, fresh = [], []
    elapsed = 0
    seen = False
    for row in rows:
        if row.get("display_samples_lost") != "0":
            raise ValueError("Incomplete display series. Use the updated performance logger.")
        for field in row["display_intervals_ms"].split():
            ms = float(field.removesuffix("r"))
            host.append(ms)
            elapsed += ms
            if not field.endswith("r"):
                if seen:
                    fresh.append(elapsed)
                elapsed = 0
                seen = True
    return host, fresh


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("logs", nargs="+", type=Path)
    parser.add_argument("--fps", type=int, default=60, help="Target display rate for the stutter threshold")
    parser.add_argument("--skip", type=int, default=0)
    parser.add_argument("--count", type=int, default=0)
    args = parser.parse_args()
    if args.fps <= 0 or min(args.skip, args.count) < 0:
        parser.error("Specify a positive rate and nonnegative window")
    for log in args.logs:
        with log.open(newline="") as f:
            rows = gameplay(list(csv.DictReader(f)), args.skip, args.count)
        print(log)
        game = [float(r["game_ms"]) for r in rows]
        host, fresh = displays(rows)
        for name, intervals, fps in (("game", game, 30), ("host", host, args.fps),
                                     ("fresh", fresh, min(120, args.fps))):
            print(name, " ".join(f"{k}={v:.3f}" for k, v in summary(intervals, fps).items()))
        for phase in ("shader", "pipeline", "cache_write", "disc", "stream", "queue_wait",
                      "fence", "vk_alloc", "recorder_grow", "texture_decode", "texture_upload",
                      "graphics_wait", "longest_idle", "limiter_late"):
            key = phase + "_ms"
            if key in rows[0]:
                values = [float(r[key]) for r in rows]
                print(f"{key:20} total {sum(values):9.3f}   max {max(values):8.3f}")


if __name__ == "__main__":
    main()
