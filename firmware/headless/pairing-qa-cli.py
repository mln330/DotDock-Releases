#!/usr/bin/env python3
"""Headless physical pairing commissioning; no account/derived credentials pass over USB.
The human enters the displayed compare code only after checking both sides.
"""
import argparse,hashlib,importlib.util,json,re,secrets,sys,time
from pathlib import Path
spec=importlib.util.spec_from_file_location('usb_bench',Path(__file__).with_name('usb-bench-cli.py'))
bench=importlib.util.module_from_spec(spec);spec.loader.exec_module(bench)
def build(cfg,rid):
    if not isinstance(cfg,dict) or type(cfg.get('utc_ms')) is not int or not 1600000000000<=cfg['utc_ms']<=9007199254620991:raise ValueError('Invalid clock')
    a=cfg.get('action');fields={'action','utc_ms'}
    if a=='begin':
        fields.add('origin')
        if not isinstance(cfg.get('origin'),str) or not re.fullmatch(r'https://[a-z0-9-]+(?:\.[a-z0-9-]+)*\.chatgpt\.site',cfg['origin']):raise ValueError('Invalid Site')
    elif a=='confirm':
        fields.add('code')
        if not isinstance(cfg.get('code'),str) or not re.fullmatch(r'[0-9]{6}',cfg['code']):raise ValueError('Invalid compare code')
    elif a=='request':
        fields.add('sample')
        if type(cfg.get('sample')) is not int or cfg['sample'] not in (1,2):raise ValueError('Invalid sample')
    elif a not in ('poll','cancel','read','event'):raise ValueError('Invalid action')
    if set(cfg)!=fields or not re.fullmatch(r'[a-f0-9]{32}',rid):raise ValueError('Unexpected fields')
    raw=json.dumps(cfg,separators=(',',':')).encode()
    if len(raw)>512:raise ValueError('Invalid size')
    return f'DDUSB1 PAIRING {rid} {len(raw)} {hashlib.sha256(raw).hexdigest()}\n'.encode()+raw+b'\n'
def receipt(line,rid):
    prefix=f'DDPAIR1 {rid} '.encode()
    if not line.startswith(prefix):return None
    state,_,extra=line[len(prefix):].rstrip(b'\r\n').partition(b' ')
    if state==b'waiting_owner':
        q=json.loads(extra)
        if set(q)!={'version','pairId','devicePublicKey','expires'} or type(q['version']) is not int or q['version']!=1 or not re.fullmatch(r'[a-f0-9]{32}',q['pairId']) or not re.fullmatch(r'04[a-f0-9]{128}',q['devicePublicKey']) or type(q['expires']) is not int:raise ValueError('Invalid public offer')
        return {'state':'waiting_owner','offer':q}
    if state==b'compare' and re.fullmatch(rb'[0-9]{6}',extra):return {'state':'compare','code':extra.decode()}
    if state==b'requested' and (m:=re.fullmatch(rb'([a-f0-9]{32}) ([a-f0-9]{32})',extra)):return {'state':'requested','box':m[1].decode(),'request_id':m[2].decode()}
    if state==b'fetched' and (m:=re.fullmatch(rb'([a-f0-9]{32}) ([1-9][0-9]{0,2}) ([a-f0-9]{64})',extra)):return {'state':'fetched','request_id':m[1].decode(),'sequence':int(m[2]),'digest':m[3].decode()}
    if state in (b'event_empty',b'event_sent',b'idle',b'waiting_activation',b'active',b'failed') and not extra:return {'state':state.decode()}
    raise ValueError('Invalid pairing receipt')
def main():
    import serial
    p=argparse.ArgumentParser();p.add_argument('--port',required=True);a=p.parse_args();raw=sys.stdin.buffer.read(1025)
    if len(raw)>1024:raise ValueError('Input too large')
    cfg=json.loads(raw);action=cfg.get('action');rid=secrets.token_hex(16);packet=build(cfg,rid);del raw,cfg
    s=serial.Serial(port=None,baudrate=115200,timeout=.25,write_timeout=3,dsrdtr=False,rtscts=False);s.port=a.port;s.dtr=False;s.rts=False;s.open()
    try:
        if s.write(packet)!=len(packet):raise RuntimeError('Partial write')
        fetched=None;metrics=None
        for line in bench.SerialLines(s, max_line=512).until(time.monotonic()+25):
            if line.startswith((b'DDPAIR1 ERROR',b'DDUSB1 ERROR')):raise RuntimeError('Device rejected pairing operation')
            r=receipt(line,rid)
            if r is not None:
                if r['state']=='fetched':
                    if action!='read' or fetched:raise RuntimeError('Unexpected read receipt')
                    fetched=r
                else:print(json.dumps(r));return
            if fetched:
                if line.startswith(f'DDUSB1 VIRTUAL_METRICS {rid} '.encode()):
                    if metrics is not None:raise RuntimeError('Duplicate metrics')
                    metrics=bench.virtual_metrics(line,rid,fetched['digest'])
                    if metrics is None:raise RuntimeError('Invalid metrics')
                if bench.expected_ack(line,rid,fetched['digest']):
                    if metrics is None:raise RuntimeError('No metrics')
                    print(json.dumps({**fetched,'state':'rendered','virtual_pixels':153600,'runtime_metrics':metrics}));return
        raise RuntimeError('No correlated receipt')
    finally:s.close()
if __name__=='__main__':
    try:main()
    except (ValueError,RuntimeError,TypeError,KeyError):print('Synthetic pairing command failed; no credential printed.',file=sys.stderr);sys.exit(1)
