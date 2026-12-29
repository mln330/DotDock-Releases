#!/usr/bin/env python3
"""Direct USB UART/native Serial-JTAG physical bench client. No network, secrets, flash/reset commands, or print of device logs."""
import argparse
import hashlib
import json
import re
import secrets
import sys
import time
from pathlib import Path

ID = re.compile(r"[0-9a-f]{32}\Z")
MAX = 6144


def build_frame(raw, rid):
    if not ID.fullmatch(rid) or not 1 <= len(raw) <= MAX or b"\0" in raw:
        raise ValueError("invalid request ID or payload length")
    view = json.loads(raw.decode("utf-8"))
    if not isinstance(view, dict) or not isinstance(view.get("view_id"), str) or not isinstance(view.get("title"), str):
        raise ValueError("expected a declarative ViewSpec; board validates exact native schema")
    digest = hashlib.sha256(raw).hexdigest()
    return f"DDUSB1 VIEW {rid} {len(raw)} {digest}\n".encode("ascii") + raw + b"\n", digest


def expected_ack(line, rid, digest):
    expected = f"DDUSB1 ACK {rid} {digest} VIRTUAL_COVERAGE 153600".encode("ascii")
    return line in (expected+b"\n", expected+b"\r\n")


def physical_ack(line, rid, digest):
    prefix = f"DDUSB1 ACK {rid} {digest} NATIVE_SNAPSHOT 153600 ".encode("ascii")
    if not line.startswith(prefix) or not line.endswith(b"\n"):
        return None
    value = line[len(prefix):].rstrip(b"\r\n")
    if line not in (prefix + value + b"\n", prefix + value + b"\r\n"):
        return None
    return value.decode("ascii") if re.fullmatch(b"[0-9a-f]{64}", value) else None


def physical_metrics(line, rid, digest):
    prefix = f"DDUSB1 METRICS {rid} {digest} ".encode("ascii")
    if not line.startswith(prefix) or not line.endswith(b"\n"):
        return None
    data = line[len(prefix):].rstrip(b"\r\n")
    if line not in (prefix+data+b"\n", prefix+data+b"\r\n"):
        return None
    fields = data.split(b" ")
    if len(fields) != 9 or any(not re.fullmatch(b"(?:0|[1-9][0-9]{0,7})", x) for x in fields):
        return None
    r, *m = map(int, fields)
    if not 0 < r < 5_000_000 or any(x > 16*1024*1024 for x in m):
        return None
    if any(m[i+1] > m[i] for i in range(0,len(m),2)):
        return None
    if any(m[i] > 1024*1024 for i in range(4)):
        return None
    return dict(zip(("render_wall_us","internal_free_before","internal_largest_before",
                     "internal_free_after","internal_largest_after","psram_free_before",
                     "psram_largest_before","psram_free_after","psram_largest_after"), (r,*m)))


def virtual_metrics(line, rid, digest):
    prefix = f"DDUSB1 VIRTUAL_METRICS {rid} {digest} ".encode("ascii")
    if not line.startswith(prefix) or not line.endswith(b"\n"):
        return None
    data = line[len(prefix):-1].rstrip(b"\r")
    if line not in (prefix+data+b"\n", prefix+data+b"\r\n"):
        return None
    fields = data.split(b" ")
    if len(fields) != 7 or any(not re.fullmatch(b"(?:0|[1-9][0-9]{0,7})", x) for x in fields):
        return None
    r, a, al, am, b, bl, bm = map(int, fields)
    if not 0 < r < 5_000_000 or max(a, al, am, b, bl, bm) > 1024*1024:
        return None
    if al > a or am > a or bl > b or bm > b or bm > am:
        return None
    return dict(zip(("render_wall_us", "internal_free_before", "internal_largest_before",
                     "internal_boot_min_before", "internal_free_after", "internal_largest_after",
                     "internal_boot_min_after"), (r,a,al,am,b,bl,bm)))


class SerialLines:
    """Bounded LF framing across serial timeouts; discard an entire oversized line."""
    def __init__(self, port, max_line=256):
        if max_line not in (256, 512):
            raise ValueError("Unsupported serial line bound")
        self.max_line = max_line
        self.port = port
        self.partial = bytearray()
        self.dropping = False
        self.ready = []

    def until(self, deadline):
        while time.monotonic() < deadline:
            if self.ready:
                yield self.ready.pop(0)
                continue
            self.port.timeout = min(0.5, max(0.001, deadline - time.monotonic()))
            # A read can end mid-line (including mid-CRLF), or contain several
            # receipts. Keep partial bytes for the next read, never parse them.
            for byte in self.port.read(128):
                if self.dropping:
                    if byte == 10:
                        self.dropping = False
                    continue
                self.partial.append(byte)
                if len(self.partial) > self.max_line:
                    self.partial.clear()
                    self.dropping = byte != 10
                elif byte == 10:
                    line = bytes(self.partial)
                    self.partial.clear()
                    self.ready.append(line)


def send(port, frame, rid, digest, cancel=False, timeout=15, receipt_json=False, physical=False, metrics=False):
    deadline = time.monotonic() + timeout
    observed_metrics = None
    if port.write(frame) != len(frame):
        print("Incomplete USB frame write", file=sys.stderr); return 2
    reader = SerialLines(port)
    for line in reader.until(deadline):
        tag = "METRICS" if physical else "VIRTUAL_METRICS"
        if metrics and line.startswith(f"DDUSB1 {tag} {rid} ".encode("ascii")):
            parsed = (physical_metrics if physical else virtual_metrics)(line, rid, digest)
            if parsed is None or observed_metrics is not None:
                print("Malformed or duplicate runtime metrics receipt", file=sys.stderr); return 2
            observed_metrics = parsed
            continue
        image_digest = physical_ack(line, rid, digest) if physical else None
        if (image_digest if physical else expected_ack(line, rid, digest)):
            if metrics and observed_metrics is None:
                print("Matching runtime metrics missing", file=sys.stderr); return 2
            if receipt_json:
                receipt = {"state":"rendered","request_id":rid,"digest":digest}
                receipt.update({"native_snapshot_pixels":153600,"native_snapshot_sha256":image_digest}
                               if physical else {"virtual_pixels":153600})
                if metrics: receipt["runtime_metrics"] = observed_metrics
                print(json.dumps(receipt, separators=(",", ":")))
            elif physical:
                print("PASS: exact request / SHA-256 / native LVGL snapshot 153600 pixels. Inspect the actual LCD; this is not panel readback.")
            else:
                print("PASS: exact request / SHA-256 / 153600 virtual pixels. AP viewer can show result; no physical panel proof.")
            if metrics and not receipt_json: print(json.dumps(observed_metrics, indent=2))
            if cancel:
                # Do not accept a clear receipt that was already buffered before
                # issuing the clear. Keep discarding any unfinished old line.
                reader.ready.clear()
                if reader.partial:
                    reader.partial.clear()
                    reader.dropping = True
                clear_frame = f"DDUSB1 CANCEL {rid}\n".encode("ascii")
                if port.write(clear_frame) != len(clear_frame):
                    print("Incomplete USB clear write", file=sys.stderr); return 2
                deadline = time.monotonic() + 8
                for line in reader.until(deadline):
                    if line in (f"DDUSB1 CANCELLED {rid}\n".encode("ascii"), f"DDUSB1 CANCELLED {rid}\r\n".encode("ascii")):
                        print("PASS: clear acknowledged"); return 0
                print("Clear response not verified", file=sys.stderr); return 2
            return 0
        if line.startswith(b"DDUSB1 ERROR "):
            print("Board rejected the USB bench request", file=sys.stderr); return 2
    print("No exact receipt. Do not retry same ID; inspect device state.", file=sys.stderr)
    return 2


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("sample", type=Path, help="Public synthetic test ViewSpec only; do not include personal data")
    p.add_argument("--port", help="Explicit board UART0 USB serial port, e.g. COM7 or /dev/ttyUSB0")
    p.add_argument("--id", default=None)
    p.add_argument("--encode-only", action="store_true", help="offline frame byte output; never opens serial")
    p.add_argument("--physical", action="store_true", help="explicit ES3C35P offline native USB-Serial-JTAG snapshot receipt; never accepts a virtual ACK")
    p.add_argument("--metrics", action="store_true", help="require matching runtime heap/render receipt (new bench firmware only; exact receipt type)")
    p.add_argument("--cancel", action="store_true", help="clear after verified render receipt")
    p.add_argument("--timeout", type=float, default=15, help="total serial receipt wait, seconds (0 < t <= 15)")
    p.add_argument("--receipt-json", action="store_true", help="machine receipt only on exact ACK; requires explicit ID/port")
    args = p.parse_args()
    if not 0 < args.timeout <= 15:
        p.error("timeout must be within (0,15]")
    if args.metrics and args.encode_only:
        p.error("--metrics cannot encode only")
    if args.receipt_json and (not args.id or not args.port or args.cancel or args.encode_only):
        p.error("--receipt-json requires explicit --id and --port and no --cancel/--encode-only")
    rid = args.id or secrets.token_hex(16)
    raw = sys.stdin.buffer.read(MAX+1) if str(args.sample)=="-" else args.sample.read_bytes()
    frame, digest = build_frame(raw, rid)
    if args.encode_only:
        sys.stdout.buffer.write(frame); return 0
    if not args.port:
        p.error("require --port or --encode-only")
    import serial  # pyserial; no installation or network performed by this script
    port = serial.Serial(port=None, baudrate=115200, timeout=0.5, write_timeout=min(3,args.timeout))
    port.dtr = False; port.rts = False; port.port = args.port
    port.open()
    try: return send(port, frame, rid, digest, args.cancel, args.timeout, args.receipt_json, args.physical, args.metrics)
    finally: port.close()

if __name__ == "__main__":
    raise SystemExit(main())
