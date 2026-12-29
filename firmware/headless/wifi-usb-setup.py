#!/usr/bin/env python3
"""Owner-run local USB Wi-Fi setup; no account credentials, network calls or logging."""
import argparse
import getpass
import hashlib
import re
import secrets
import sys
import time
from pathlib import Path
import importlib.util

spec = importlib.util.spec_from_file_location("usb_bench", Path(__file__).with_name("usb-bench-cli.py"))
bench = importlib.util.module_from_spec(spec)
spec.loader.exec_module(bench)

def frame(ssid, password, rid):
    if not re.fullmatch(r"[0-9a-f]{32}", rid) or not 1 <= len(ssid) <= 32 or not 8 <= len(password) <= 63 or b"\0" in ssid+password:
        raise ValueError("Enter a valid network name and WPA2 password.")
    payload = ssid.hex().encode() + b" " + password.hex().encode()
    return f"DDUSB1 WIFI {rid} {len(payload)} {hashlib.sha256(payload).hexdigest()}\n".encode() + payload + b"\n"

def status_line(line, rid):
    prefix=f"DDUSB1 WIFI_STATUS {rid} ".encode()
    if line in (prefix+b"PENDING\n",prefix+b"PENDING\r\n"):
        return ""
    match=re.fullmatch(re.escape(prefix)+rb"CONNECTED (http://(?:[0-9]{1,3}\.){3}[0-9]{1,3}#[0-9a-f]{32})\r?\n",line)
    if match:
        return match[1].decode("ascii")
    return None

def run(port, packet, rid, timeout=40):
    reader=bench.SerialLines(port)
    if port.write(packet)!=len(packet):
        raise RuntimeError("USB write incomplete.")
    del packet
    accepted=f"DDUSB1 WIFI {rid} ACCEPTED".encode()
    for line in reader.until(time.monotonic()+5):
        if line in (accepted+b"\n",accepted+b"\r\n"):
            break
        if line in (f"DDUSB1 WIFI {rid} REJECTED\n".encode(),f"DDUSB1 WIFI {rid} REJECTED\r\n".encode()):
            raise RuntimeError("Board rejected setup.")
    else:
        raise RuntimeError("Wi-Fi command did not receive an exact ACK.")
    deadline=time.monotonic()+timeout
    while time.monotonic()<deadline:
        query=secrets.token_hex(16)
        command=f"DDUSB1 WIFI_STATUS {query}\n".encode()
        if port.write(command)!=len(command):
            raise RuntimeError("USB status write incomplete.")
        for line in reader.until(min(deadline,time.monotonic()+3)):
            value=status_line(line,query)
            if value is not None:
                if value:
                    return value
                break
        time.sleep(1)
    raise RuntimeError("Board did not report a usable Wi-Fi address. Check SSID/password and 2.4 GHz availability.")

def main():
    import serial
    p=argparse.ArgumentParser()
    p.add_argument("port")
    a=p.parse_args()
    # Prompt only in owner-controlled local console. Never use command-line password.
    ssid=input("Home Wi-Fi network name (SSID): ").encode("utf-8")
    password=getpass.getpass("Wi-Fi password (hidden; not saved): ").encode("utf-8")
    rid=secrets.token_hex(16)
    packet=frame(ssid,password,rid)
    del password,ssid
    port=serial.Serial(port=None,baudrate=115200,timeout=.5,write_timeout=5,dsrdtr=False,rtscts=False)
    port.dtr=False
    port.rts=False
    port.port=a.port
    port.open()
    try:
        link=run(port,packet,rid)
    finally:
        port.close()
    print("Connected! Open this private, temporary public-test viewer link in the desktop browser:")
    print(link)

if __name__=="__main__":
    try:
        main()
    except (ValueError,RuntimeError) as exc:
        print(str(exc),file=sys.stderr)
        sys.exit(1)
