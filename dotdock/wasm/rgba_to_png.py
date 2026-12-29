from pathlib import Path
import struct,zlib,sys
root=Path(sys.argv[1])
def chunk(k,data):return struct.pack('>I',len(data))+k+data+struct.pack('>I',zlib.crc32(k+data)&0xffffffff)
for p in root.glob('*.rgba'):
 b=p.read_bytes();raw=b''.join(b'\0'+b[y*320*4:(y+1)*320*4] for y in range(480));png=b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',320,480,8,6,0,0,0))+chunk(b'IDAT',zlib.compress(raw))+chunk(b'IEND',b'');p.with_suffix('.png').write_bytes(png);p.unlink()
