#!/usr/bin/env python3
"""Synthetic device mailbox commissioning. Secret JSON via stdin only; no logs."""
import argparse, hashlib, importlib.util, json, re, secrets, sys, time
from pathlib import Path
spec=importlib.util.spec_from_file_location("usb_bench",Path(__file__).with_name("usb-bench-cli.py"))
bench=importlib.util.module_from_spec(spec);spec.loader.exec_module(bench)
def build(cfg,rid):
    if set(cfg) not in ({"origin","box","reader","status","utc_ms","last_seq"},{"origin","box","reader","status","utc_ms","last_seq","sample"}):
        raise ValueError("Unexpected setup fields")
    if not re.fullmatch(r"https://[a-z0-9-]+(?:\.[a-z0-9-]+)*\.chatgpt\.site",cfg["origin"]):
        raise ValueError("Unexpected Site origin")
    for name,n in (("box",32),("reader",64),("status",64)):
        if not isinstance(cfg[name],str) or not re.fullmatch(r"[0-9a-f]{%d}"%n,cfg[name]):
            raise ValueError("Invalid scoped synthetic key")
    if type(cfg["utc_ms"])!=int or cfg["utc_ms"]<1600000000000 or type(cfg["last_seq"])!=int or cfg["last_seq"]<0 or ("sample" in cfg and cfg["sample"] not in (1,2)):
        raise ValueError("Invalid synthetic settings")
    raw=json.dumps(cfg,separators=(",",":")).encode()
    if not 1<=len(raw)<=512:raise ValueError("Invalid setup size")
    return f"DDUSB1 MAILBOX {rid} {len(raw)} {hashlib.sha256(raw).hexdigest()}\n".encode()+raw+b"\n"
def run(port,packet,rid,requesting,timeout=30):
    if port.write(packet)!=len(packet):raise RuntimeError("Incomplete USB command")
    fetched=None;metrics=None
    for line in bench.SerialLines(port).until(time.monotonic()+timeout):
        p=f"DDMAIL1 REQUESTED {rid} ".encode()
        if requesting and line.startswith(p):
            value=line[len(p):].rstrip(b"\r\n")
            if re.fullmatch(b"[a-f0-9]{32}",value):return {"state":"requested","request_id":value.decode()}
            raise RuntimeError("Malformed correlated request ID")
        p=f"DDMAIL1 FETCHED {rid} ".encode()
        if not requesting and line.startswith(p):
            m=re.fullmatch(rb"([1-9][0-9]{0,15}) ([a-f0-9]{64})\r?\n",line[len(p):])
            if not m or fetched:raise RuntimeError("Malformed or duplicate download receipt")
            fetched=(int(m[1]),m[2].decode())
        if fetched:
            seq,digest=fetched
            if line.startswith(f"DDUSB1 VIRTUAL_METRICS {rid} ".encode()):
                if metrics is not None:raise RuntimeError("Duplicate metrics")
                metrics=bench.virtual_metrics(line,rid,digest)
                if metrics is None:raise RuntimeError("Invalid metrics")
            if bench.expected_ack(line,rid,digest):
                if metrics is None:raise RuntimeError("Metrics absent")
                return {"state":"rendered","sequence":seq,"digest":digest,"virtual_pixels":153600,"runtime_metrics":metrics}
        if line.startswith((b"DDMAIL1 ERROR ",b"DDUSB1 ERROR ")):
            raise RuntimeError("Board rejected or failed synthetic transaction")
    raise RuntimeError("Missing exact synthetic transaction receipt")
def main():
    import serial
    p=argparse.ArgumentParser();p.add_argument("--port",required=True);a=p.parse_args()
    raw=sys.stdin.buffer.read(1025)
    if len(raw)>1024:raise ValueError("Input too large")
    cfg=json.loads(raw);rid=secrets.token_hex(16);packet=build(cfg,rid);requesting="sample" in cfg
    del cfg,raw
    s=serial.Serial(port=None,baudrate=115200,timeout=.25,write_timeout=5,dsrdtr=False,rtscts=False)
    s.port=a.port;s.dtr=False;s.rts=False;s.open()
    try:receipt=run(s,packet,rid,requesting)
    finally:s.close()
    print(json.dumps(receipt))
if __name__=="__main__":
    try:main()
    except (ValueError,RuntimeError,KeyError,TypeError):print("Synthetic mailbox setup or transaction failed; no credentials printed.",file=sys.stderr);sys.exit(1)
