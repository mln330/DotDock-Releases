"""Read-only v23 evidence integrity check; never a flash authorization."""
import argparse
import csv
import hashlib
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
APP_BYTES = 4_133_104   # recorded esptool conversion, not a currently present binary
APP_SHA = "0023d78395fd437d9a8a6902bf1e382d24d1ce5341cd35e3a403457ecfff6ea7"
WASM_SHA = "74dcd6fa16c76ade79f00c426e23dfc39728e0c9e05a6255f796837357ade49c"

def need(condition, message):
    if not condition:
        raise ValueError(message)

def digest(path):
    with path.open("rb") as data:
        return hashlib.file_digest(data, "sha256").hexdigest()

def check_hashes(base, manifest):
    checked = set()
    for line in manifest.read_text().splitlines():
        expected, rel = line.split(maxsplit=1)
        path = (base / rel).resolve()
        need(path.is_relative_to(base.resolve()) and path not in checked,
             "unsafe or duplicate manifest path")
        need(digest(path) == expected, f"hash mismatch: {rel}")
        checked.add(path)
    need(checked, "empty manifest")
    return len(checked)

def check_partitions(lines, app_bytes):
    """Check explicit offsets, flash end, no collision, and equal OTA slots."""
    rows = []
    for row in csv.reader(line for line in lines if line.strip() and not line.lstrip().startswith("#")):
        name, kind, subtype, offset, size, *_ = [p.strip() for p in row]
        off, length = int(offset, 0), int(size, 0)
        need(off >= 0x9000 and off % 4096 == 0 and length > 0 and length % 4096 == 0,
             "bad partition alignment")
        need(kind != "app" or off % 65536 == 0, "bad app alignment")
        rows.append((off, off+length, name, kind, subtype))
    rows.sort()
    need(len({r[2] for r in rows}) == len(rows), "duplicate partition name")
    need(all(a[1] <= b[0] for a, b in zip(rows, rows[1:])), "overlapping partitions")
    need(rows and rows[-1][1] <= 16*1024*1024, "partition outside 16 MiB flash")
    apps = [r for r in rows if r[3] == "app" and r[4] in ("ota_0", "ota_1")]
    need(len(apps) == 2 and {r[4] for r in apps} == {"ota_0","ota_1"},
         "missing OTA slots")
    sizes = {r[1]-r[0] for r in apps}
    need(len(sizes) == 1, "different OTA capacities")
    slot = sizes.pop()
    free = slot-app_bytes
    need(app_bytes > 0 and free*10 >= slot, "less than 10% OTA headroom")
    return {"slot_bytes": slot, "app_bytes_recorded": app_bytes, "free_bytes": free,
            "free_percent": round(100*free/slot, 3)}

def check_receipts(dash, line):
    need(dash["wasmSha256"] == WASM_SHA, "dashboard receipt references wrong WASM")
    need(dash["designs"] == 24 and dash["successfulThemeRenders"] == 48
         and not dash["fails"] and dash["egress"] == 0, "dashboard regression failed")
    need(dash["soak"]["iterations"] == 512 and not dash["soak"]["failures"]
         and dash["soak"]["heapInitial"] == dash["soak"]["heapFinal"], "general soak failed")
    need(line["iterations"] == 2000 and line["postWarmupIterations"] == 1988
         and line["networkCalls"] == 0 and line["maximumLineCharts"] == 8
         and line["maximumPointsPerChart"] == 8
         and line["wasmLinearMemoryBytes"]["warm"] == line["wasmLinearMemoryBytes"]["peak"],
         "line soak failed")

def verify(root=ROOT, app=None):
    records = root / "docs/validation-v23"
    checked = check_hashes(root / "dotdock", records / "native-source-SHA256SUMS")
    checked += check_hashes(root, records / "browser-and-board-SHA256SUMS")
    need(checked == 13, "missing v23 input hashes")
    need(digest(root / "browser/dist/dotdock-renderer-v23.wasm") == WASM_SHA, "wrong WASM")
    report = check_partitions((root/"boards/lcdwiki_es3c35p/partitions.csv").read_text().splitlines(),
                              APP_BYTES)
    check_receipts(json.loads((records/"dashboard-regression.json").read_text()),
                   json.loads((records/"line-chart-extended-2000.json").read_text()))
    observed_app = False
    if app is not None:
        need(app.stat().st_size == APP_BYTES and digest(app) == APP_SHA,
             "app does not match recorded v23 artifact")
        observed_app = True
    return {"source_and_artifact_files": checked, **report,
            "stored_soak_receipts": "consistent", "target_app_bytes_rechecked": observed_app,
            "physical_release_ready": False}

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--app", type=Path, help="optional existing app file to verify, never flash")
    args = parser.parse_args()
    try:
        print(json.dumps(verify(app=args.app), indent=2))
    except (ValueError, OSError, KeyError, TypeError) as e:
        parser.exit(1, f"EVIDENCE REJECTED: {e}\n")
