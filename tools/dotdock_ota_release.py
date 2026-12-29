#!/usr/bin/env python3
"""Owner-operated GitHub release packaging for native DotDock.

Never accepts a private key; secure-boot image and detached manifest signature
come from the owner's already protected local signing process. No network
operation except the explicitly named stage/publish actions. No repository
creation/visibility changes; stage/publish only a previously approved PUBLIC
release feed. Source history must be independently reviewed before any visibility change. Run with the installed ESP-IDF Python environment.
"""
from __future__ import annotations
import argparse
import hashlib
import json
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import padding, rsa

BOARD = "lcdwiki_es3c35p"
ASSET = "dotdock-esp32s3.bin"
MANIFEST = "dotdock.manifest"
NOTICE_FILES = ("LICENSE", "THIRD_PARTY_NOTICES.md")
HASHED_FILES = (ASSET, MANIFEST, *NOTICE_FILES)
RELEASE_FILES = (*HASHED_FILES, "SHA256SUMS")
SOURCE_ROOT = Path(__file__).resolve().parents[1]
SLOT_BYTES = 0x480000
MAX_SEQ = 999999999
VERSION = re.compile(r"dd([1-9]\d{0,8})-(0|[1-9]\d{0,4})\.(0|[1-9]\d{0,4})\.(0|[1-9]\d{0,4})", re.ASCII)
REPO = re.compile(r"[A-Za-z0-9._-]{1,39}/[A-Za-z0-9._-]{1,100}", re.ASCII)
PUB_PEM = re.compile(rb"-----BEGIN PUBLIC KEY-----\r?\n[A-Za-z0-9+/=\r\n]+-----END PUBLIC KEY-----\r?\n?", re.ASCII)
OWNER_ORIGIN = re.compile(rb"https://[a-zA-Z0-9.-]+\.chatgpt\.site(?:[/:\x00\x20]|$)")
PRIVATE_PEM = re.compile(rb"-----BEGIN (?:[A-Z]+ )?PRIVATE KEY-----\r?\n[A-Za-z0-9+/=\r\n]{64,}")

class ReleaseError(Exception):
    pass

def safe_public_key(path: Path):
    data = path.read_bytes()
    if len(data) > 1024 or not PUB_PEM.fullmatch(data):
        raise ReleaseError("Expected exactly one public-key PEM (not a private key).")
    key = serialization.load_pem_public_key(data)
    if not isinstance(key, rsa.RSAPublicKey) or key.key_size != 3072:
        raise ReleaseError("RSA-3072 public key required.")
    return key

def parse_header(data: bytes) -> tuple[int, str]:
    if len(data) < 336 or len(data) > SLOT_BYTES or len(data) % 4096:
        raise ReleaseError("Signed image must fit the 0x480000 application slot and be sector-aligned.")
    if data[0] != 0xe9 or not 0 < data[1] <= 16 or int.from_bytes(data[12:14], "little") != 9:
        raise ReleaseError("Not a valid ESP32-S3 application header.")
    if int.from_bytes(data[32:36], "little") != 0xABCD5432 or data[80:112].split(b"\0",1)[0] != b"wisp":
        raise ReleaseError("Not a Wisp application descriptor.")
    if int.from_bytes(data[288:292], "little") != 0x42505357 or data[292:294] != b"\x01\x00":
        raise ReleaseError("Missing Wisp board descriptor.")
    if data[296:336].split(b"\0",1)[0] != BOARD.encode("ascii"):
        raise ReleaseError("Wrong LCD board model.")
    ver = data[48:80]
    if b"\0" not in ver:
        raise ReleaseError("App version is not NUL-terminated.")
    version = ver.split(b"\0",1)[0].decode("ascii")
    match = VERSION.fullmatch(version)
    if match is None:
        raise ReleaseError("Use a product version dd<sequence>-MAJOR.MINOR.PATCH.")
    return int(match[1]), version

def feed_ok(repo: str) -> bool:
    return bool(REPO.fullmatch(repo) and all(x not in {".",".."} for x in repo.split("/")))

def canonical(data: bytes, repo: str) -> bytes:
    if not feed_ok(repo):
        raise ReleaseError("Invalid public release feed.")
    seq, version = parse_header(data)
    digest = hashlib.sha256(data).hexdigest()
    return (f"DOTDOCK-OTA-1\nboard={BOARD}\nfeed={repo}\nsequence={seq}\nversion={version}\n"
            f"size={len(data)}\nsha256={digest}\n").encode("ascii")

def guard_public(data: bytes) -> None:
    # Not a complete secret detector. The release operator must additionally
    # inspect build inputs, symbols, strings and configuration. Critically,
    # reject the current per-owner gateway build; no workaround switch.
    if OWNER_ORIGIN.search(data):
        raise ReleaseError("Owner gateway origin embedded in application; do not publish. Build a reviewed generic image first.")
    if PRIVATE_PEM.search(data):
        raise ReleaseError("Private-key material suspected in application; do not publish.")

def verify_secure_boot(image: Path, public: Path) -> None:
    safe_public_key(public)
    result = subprocess.run([sys.executable,"-m","espsecure","verify-signature","--version","2",
        "--keyfile",str(public),str(image)], capture_output=True, timeout=60)
    if result.returncode:
        raise ReleaseError("ESP secure-boot signature verification failed.")

def validate_unsigned_body(image: Path, boot_public: Path, repo: str) -> tuple[bytes, bytes]:
    data = image.read_bytes()
    body = canonical(data,repo)
    guard_public(data)
    verify_secure_boot(image, boot_public)
    return data, body

def verify_manifest_blob(blob: bytes, data: bytes, manifest_public: Path, repo: str) -> None:
    body = canonical(data,repo)
    if not blob.startswith(body+b"signature=") or not blob.endswith(b"\n"):
        raise ReleaseError("Manifest does not match exact signed image.")
    sig = blob[len(body)+len(b"signature="):-1]
    if len(sig) != 768 or not re.fullmatch(rb"[0-9a-f]+", sig):
        raise ReleaseError("Malformed manifest signature.")
    key = safe_public_key(manifest_public)
    try:
        key.verify(bytes.fromhex(sig.decode()),body,padding.PKCS1v15(),hashes.SHA256())
    except Exception:
        raise ReleaseError("Manifest signature invalid.") from None

def pack(args):
    if not args.generic_reviewed:
        raise ReleaseError("Inspect build configuration and confirm the image is generic with --generic-reviewed.")
    data, body = validate_unsigned_body(args.image,args.boot_public,args.repo)
    supplied = args.body.read_bytes()
    signature = args.signature.read_bytes()
    if supplied != body or len(signature) != 384:
        raise ReleaseError("Detached signature/body does not match the exact signed image.")
    blob = body+b"signature="+signature.hex().encode()+b"\n"
    verify_manifest_blob(blob,data,args.manifest_public,args.repo)
    if args.output.exists():
        raise ReleaseError("Output directory must not exist (avoid overwriting releases).")
    args.output.mkdir(parents=True)
    (args.output/ASSET).write_bytes(data)
    (args.output/MANIFEST).write_bytes(blob)
    for name in NOTICE_FILES:
        shutil.copyfile(SOURCE_ROOT/name,args.output/name)
    (args.output/"SHA256SUMS").write_text(
        "".join(f"{hashlib.sha256((args.output/name).read_bytes()).hexdigest()}  {name}\n" for name in HASHED_FILES),encoding="ascii",newline="\n")
    seq, version = parse_header(data)
    print(f"Verified release package: {version}, tag dotdock-ota-{seq}; not uploaded.")

def package_info(args):
    expected = set(RELEASE_FILES)
    if not args.package.is_dir() or {p.name for p in args.package.iterdir()} != expected:
        raise ReleaseError("Release package must contain only expected firmware, manifest, checksums and license notices.")
    image = args.package/ASSET
    data, _ = validate_unsigned_body(image,args.boot_public,args.repo)
    verify_manifest_blob((args.package/MANIFEST).read_bytes(),data,args.manifest_public,args.repo)
    sums = "".join(f"{hashlib.sha256((args.package/name).read_bytes()).hexdigest()}  {name}\n"
                   for name in HASHED_FILES)
    for name in NOTICE_FILES:
        if (args.package/name).read_bytes()!=(SOURCE_ROOT/name).read_bytes():
            raise ReleaseError("Release license notices must match reviewed source.")
    if (args.package/"SHA256SUMS").read_text(encoding="ascii") != sums:
        raise ReleaseError("SHA256SUMS does not match the release package.")
    return parse_header(data)

def gh(args, *items):
    # Explicit target, never infer repo from the working directory.
    result = subprocess.run(["gh",*items,"--repo",args.repo],capture_output=True,text=True,timeout=180)
    if result.returncode:
        raise ReleaseError("GitHub CLI command failed. Inspect the approved public release repository before retrying.")
    return result.stdout

def approved_public_repo(args):
    if not feed_ok(args.repo) or args.repo != args.confirm_public_release_repo:
        raise ReleaseError("Explicit exact public release repository confirmation required.")
    # The existing source repository is allowed as a release feed ONLY
    # after separate approval and an independent history audit. This tool
    # never makes it public or changes its repository settings.
    if args.repo.rsplit("/",1)[-1].casefold()=="dotdock" and not getattr(args,"source_history_reviewed",False):
        raise ReleaseError("The source release feed requires a completed history audit and explicit --source-history-reviewed.")
    # gh repo view takes the repository as a positional argument.
    result = subprocess.run(["gh","repo","view",args.repo,"--json","visibility,nameWithOwner,isFork"],
                            capture_output=True,text=True,timeout=60)
    if result.returncode:
        raise ReleaseError("Cannot independently verify the target repository.")
    info=json.loads(result.stdout)
    if info.get("visibility")!="PUBLIC" or info.get("nameWithOwner","").casefold()!=args.repo.casefold() or info.get("isFork") is not False:
        raise ReleaseError("Target is not the exact non-fork public release repository.")

def download_compare(args, tag):
    meta=json.loads(gh(args,"release","view",tag,"--json","assets,isDraft,tagName"))
    if meta.get("tagName")!=tag or meta.get("isDraft") is not True or {a.get("name") for a in meta.get("assets",[])}!=set(RELEASE_FILES):
        raise ReleaseError("Expected exact draft release and asset names; do not publish.")
    with tempfile.TemporaryDirectory() as td:
        gh(args,"release","download",tag,"--dir",td)
        for name in RELEASE_FILES:
            if hashlib.sha256((Path(td)/name).read_bytes()).digest()!=hashlib.sha256((args.package/name).read_bytes()).digest():
                raise ReleaseError("Draft asset bytes differ from local verified package.")

def stage(args):
    seq,version=package_info(args); approved_public_repo(args)
    tag=f"dotdock-ota-{seq}"
    # Refuse overwrite: gh release create fails if the tag already exists.
    gh(args,"release","create",tag,*[str(args.package/n) for n in RELEASE_FILES],
       "--draft","--title",f"DotDock {version}","--notes","Signed DotDock ESP32-S3 application release.")
    download_compare(args,tag)
    print(f"Draft {tag} uploaded and bytes verified. Not public yet; publish is a separate command.")

def publish(args):
    seq,version=package_info(args); approved_public_repo(args)
    tag=f"dotdock-ota-{seq}"
    download_compare(args,tag)
    # Do not move 'latest' backwards (even if private/draft release exists).
    # --exclude-drafts/--exclude-pre-releases available in current gh versions.
    existing=json.loads(gh(args,"release","list","--exclude-drafts","--exclude-pre-releases","--limit","100",
                           "--json","tagName"))
    for item in existing:
        match=re.fullmatch(r"dotdock-ota-([1-9]\d{0,8})",item.get("tagName",""))
        if match and int(match[1])>=seq:
            raise ReleaseError("An equal or higher sequence is already published.")
    if len(existing)>=100:
        raise ReleaseError("Release history exceeds this bounded check; reconcile history before publication.")
    gh(args,"release","edit",tag,"--draft=false","--latest")
    print(f"Published {tag}. Device still requires native user Check then Install.")

def prepare(args):
    if not args.generic_reviewed:
        raise ReleaseError("Inspect build configuration and confirm the image is generic with --generic-reviewed.")
    _,body=validate_unsigned_body(args.image,args.boot_public,args.repo)
    with args.output.open("xb") as output:
        output.write(body)
    print(f"Prepared canonical manifest body: {args.output}. Sign it in the owner's signing environment (RSA PKCS#1 v1.5 SHA-256).")

def main():
    p=argparse.ArgumentParser(description=__doc__)
    sub=p.add_subparsers(dest="cmd",required=True)
    a=sub.add_parser("prepare");a.add_argument("--image",type=Path,required=True);a.add_argument("--boot-public",type=Path,required=True)
    a.add_argument("--output",type=Path,required=True);a.add_argument("--generic-reviewed",action="store_true");a.add_argument("--repo",required=True)
    b=sub.add_parser("pack");b.add_argument("--image",type=Path,required=True);b.add_argument("--boot-public",type=Path,required=True)
    b.add_argument("--manifest-public",type=Path,required=True);b.add_argument("--body",type=Path,required=True)
    b.add_argument("--signature",type=Path,required=True);b.add_argument("--output",type=Path,required=True)
    b.add_argument("--generic-reviewed",action="store_true");b.add_argument("--repo",required=True)
    for mode in ["verify","stage","publish"]:
        c=sub.add_parser(mode);c.add_argument("--package",type=Path,required=True)
        c.add_argument("--boot-public",type=Path,required=True);c.add_argument("--manifest-public",type=Path,required=True)
        c.add_argument("--repo",required=True)
        if mode!="verify":
            c.add_argument("--confirm-public-release-repo",required=True)
            c.add_argument("--source-history-reviewed",action="store_true",help="Confirm independent history audit of the already-public source repo; this does not change visibility.")
    args=p.parse_args()
    try:
        {"prepare":prepare,"pack":pack,"verify":lambda a: print("Verified package:",package_info(a)),
         "stage":stage,"publish":publish}[args.cmd](args)
    except (ReleaseError,ValueError,OSError,subprocess.SubprocessError) as err:
        raise SystemExit(f"Not completed: {err}") from None

if __name__=="__main__":
    main()
