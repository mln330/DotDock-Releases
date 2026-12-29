"""Check a previously built Wisp fallback ZIP, without extraction or device access."""
import argparse
import hashlib
import json
from pathlib import Path
from zipfile import ZipFile, BadZipFile

RECEIPTS=Path(__file__).resolve().parents[2]/"docs/validation-v23/wisp-fallback-archive-audit.json"
PARTITION_HASH="b36c4bd8a170942f37688a3bf5cee8c1420f32b52ae4949b9e56696c2f1c659a"
MAX_FLASH=16*1024*1024

def require(condition,reason):
    if not condition:
        raise ValueError(reason)

def sha(data):
    return hashlib.sha256(data).hexdigest()

def verify_archive(path,receipt):
    require(path.stat().st_size==receipt["archive_size"],"unexpected archive size")
    with path.open("rb") as data:
        require(hashlib.file_digest(data,"sha256").hexdigest()==receipt["archive_sha256"],"wrong archive digest")
    with ZipFile(path) as z:
        require(z.testzip() is None,"ZIP CRC failure")
        is_combined=receipt["source"]=="2614446"
        pre="firmware/" if is_combined else "Wisp-Standalone/firmware/"
        name=("wisp-es3c35p-combined-voice-admin-2614446-merged.bin" if is_combined
              else "wisp-lcdwiki-es3c35p-merged.bin")
        manifest="SHA256SUMS-combined.txt" if is_combined else "SHA256SUMS.txt"
        checks=0
        for line in z.read(pre+manifest).decode().splitlines():
            expected,f=line.split(maxsplit=1);f=f.strip().lstrip("*")
            require(sha(z.read(pre+f))==expected,"inner checksum mismatch")
            checks+=1
        require(checks==receipt["checksum_entries_verified"],"missing checksums")
        merged=z.read(pre+name)
        require(len(merged)==receipt["merged_bytes"]<=MAX_FLASH and sha(merged)==receipt["merged_sha256"],"wrong merged artifact")
        cur=0
        for region in receipt["regions"]:
            start=region["offset"]
            end=start+region["size"]
            require(cur<=start<end<=len(merged),"invalid region bounds")
            gap=merged[cur:start]
            require(gap.count(b"\xff")==len(gap),"unexpected non-erased gap")
            data=z.read(pre+region["name"])
            require(sha(data)==region["sha256"] and merged[start:end]==data,"region mismatch")
            cur=end
        require(cur==len(merged) and len(receipt["regions"])==6,"unexpected regions or tail")
        table=z.read(pre+"partition_table/partition-table.bin")
        require(sha(table)==PARTITION_HASH,"different partition table")
        app=z.read(pre+"wisp.bin")
        require(0x480000-len(app)==receipt["ota_free_bytes"]>0,"wrong app capacity")
        if is_combined:
            require(z.read(pre+"Wisp-Combined-Voice-Admin-2614446-app-only.bin")==app,"app-only mismatch")
    return {"archive":receipt["archive"],"verified":True,"exact_flash_regions":6,
            "partition_table_compatible":True,"ota_free_bytes":receipt["ota_free_bytes"],
            "physical_release_ready":False}

if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive",type=Path,nargs="+")
    args=parser.parse_args()
    receipts={x["archive"]:x for x in json.loads(RECEIPTS.read_text())["builds"]}
    try:
        for path in args.archive:
            require(path.name in receipts,"unknown fallback archive")
            print(json.dumps(verify_archive(path,receipts[path.name])))
    except (OSError,ValueError,KeyError,BadZipFile) as exc:
        parser.exit(1,f"FALLBACK ARCHIVE REJECTED: {exc}\n")
