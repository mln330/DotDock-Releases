#!/usr/bin/env python3
"""Read a captured WISP_PERF log. Only output numeric fields; never store raw logs."""
import argparse
import json
import math
import sys

KEYS = ("fps", "cpu", "flush_ms", "frames", "heap_internal_free",
        "heap_large_free", "wisp_fps", "wisp_ms")
NONNEG_INT = {"cpu", "frames", "heap_internal_free", "heap_large_free"}

def parse(lines):
    samples, invalid = [], 0
    for line in lines:
        # Match only the diagnostic event, not arbitrary JSON in device logs.
        at = line.find("WISP_PERF ")
        if at < 0:
            continue
        try:
            obj = json.loads(line[at + len("WISP_PERF "):].strip())
            if not isinstance(obj, dict) or any(k not in obj for k in KEYS):
                raise ValueError("missing diagnostic field")
            for k in KEYS:
                x = obj[k]
                if type(x) not in (int, float) or not math.isfinite(x) or x < 0:
                    raise ValueError("invalid diagnostic value")
                if k in NONNEG_INT and (type(x) is not int or x > 2**63-1):
                    raise ValueError("invalid integer")
            if obj["cpu"] > 100 or not obj["heap_internal_free"] or not obj["heap_large_free"]:
                raise ValueError("unavailable or invalid heap")
            samples.append({k: obj[k] for k in KEYS})
        except (ValueError, TypeError, OverflowError):
            invalid += 1
    return samples, invalid

def percentile(values, fraction):
    ordered = sorted(values)
    return ordered[max(0, min(len(ordered)-1, math.ceil(len(ordered)*fraction)-1))]

def summarize(samples, invalid, mode="exercise", min_samples=12):
    floor = (60 if mode == "idle" else 40) * 1024
    if not samples or len(samples) < min_samples or invalid:
        return {"state":"incomplete", "valid_samples":len(samples), "invalid_samples":invalid,
                "minimum_samples":min_samples, "note":"No pass inferred from incomplete or malformed diagnostics."}
    first, last = samples[0], samples[-1]
    internal = [s["heap_internal_free"] for s in samples]
    large = [s["heap_large_free"] for s in samples]
    # A frame counter reset is a device/runtime continuity concern, not a pass.
    resets = sum(b["frames"] < a["frames"] for a,b in zip(samples,samples[1:]))
    low_water = min(internal)
    return {
        "state":"attention" if low_water < floor or resets else "sample_floor_met",
        "mode":mode, "valid_samples":len(samples), "invalid_samples":invalid,
        "observed_internal_min_bytes":low_water, "provisional_internal_floor_bytes":floor,
        "observed_large_heap_min_bytes":min(large),
        "internal_last_minus_first_bytes":last["heap_internal_free"]-first["heap_internal_free"],
        "large_heap_last_minus_first_bytes":last["heap_large_free"]-first["heap_large_free"],
        "frame_counter_decreases":resets,
        "fps_p50":percentile([s["fps"] for s in samples],.5),
        "flush_ms_p95":percentile([s["flush_ms"] for s in samples],.95),
        "ui_handler_wall_time_percent_p95":percentile([s["cpu"] for s in samples],.95),
        "note":"Sampled floors only; no total CPU, minimum-ever heap, largest contiguous block, Wi-Fi/audio, or release-pass claim.",
    }

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("log", help="Saved serial console log, '-' reads stdin")
    ap.add_argument("--mode", choices=("idle","exercise"), default="exercise")
    ap.add_argument("--min-samples", type=int, default=12)
    a=ap.parse_args()
    if not 2 <= a.min_samples <= 100000:
        ap.error("minimum samples must be 2–100000")
    if a.log == "-":
        samples, invalid=parse(sys.stdin)
    else:
        with open(a.log,encoding="utf-8",errors="replace") as f:
            samples,invalid=parse(f)
    result=summarize(samples,invalid,a.mode,a.min_samples)
    print(json.dumps(result,indent=2))
    return 0 if result["state"]=="sample_floor_met" else 2
if __name__=="__main__":
    sys.exit(main())
