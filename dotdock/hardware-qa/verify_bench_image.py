"""Read-only inspection of the exact v23 merged bench image; never flashes."""
import argparse
import hashlib
import json
from pathlib import Path

DEFAULT = Path(__file__).resolve().parents[2]/"docs/validation-v23/bench-image-receipt.json"
EXPECTED = {"bootloader": (0, 0x8000), "partition-table": (0x8000, 0x9000),
            "ota-data": (0xf000, 0x11000), "app": (0x20000, 0x4a0000),
            "glyphs": (0x920000, 0xa40000), "fonts": (0xd30000, 0x1000000)}

def need(ok, reason):
    if not ok:
        raise ValueError(reason)

def verify(data, manifest, expected_regions=EXPECTED, expected_size=16*1024*1024):
    need(manifest["flash_bytes"] == expected_size and len(data) == expected_size, "wrong image size")
    regions = sorted(manifest["regions"], key=lambda r:r["offset"])
    need(len(regions) == len(expected_regions) and {r["name"] for r in regions} == set(expected_regions),
         "wrong region inventory")
    cursor = 0
    for region in regions:
        start = region["offset"]
        end = start+region["size"]
        expected_start, limit = expected_regions[region["name"]]
        need(start == expected_start and cursor <= start < end <= limit <= len(data), "bad region range")
        gap = data[cursor:start]
        need(gap.count(b"\xff") == len(gap), "non-erased gap")
        need(hashlib.sha256(data[start:end]).hexdigest()==region["sha256"], "region digest mismatch")
        cursor = end
    tail = data[cursor:]
    need(tail.count(b"\xff") == len(tail), "non-erased tail")
    need(hashlib.sha256(data).hexdigest()==manifest["image_sha256"], "whole image digest mismatch")
    return {"size_bytes": len(data), "regions":len(regions), "all_region_bytes_verified":True,
            "all_unused_bytes_erased":True, "physical_release_ready":False}

if __name__ == "__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image",type=Path)
    parser.add_argument("--manifest",type=Path,default=DEFAULT)
    args=parser.parse_args()
    try:
        need(args.image.stat().st_size==16*1024*1024,"wrong image size")
        print(json.dumps(verify(args.image.read_bytes(),json.loads(args.manifest.read_text())),indent=2))
    except (ValueError,OSError,KeyError,TypeError) as exc:
        parser.exit(1,f"BENCH IMAGE REJECTED: {exc}\n")
