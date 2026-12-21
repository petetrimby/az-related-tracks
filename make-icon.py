"""Draw two overlapping vinyl records with a shared pulse."""
import struct,zlib,math
from pathlib import Path
def chunk(k,data):
    return struct.pack('>I',len(data))+k+data+struct.pack('>I',zlib.crc32(k+data))
def color(x,y):
    a=math.hypot(x-93,y-128)
    b=math.hypot(x-163,y-128)
    ink=(11,19,34)
    if 61<a<74 and (x<128 or y<128):return (51,223,217)
    if 61<b<74:return (97,143,255)
    if 61<a<74:return (51,223,217)
    if min(a,b)<10:return (251,252,255)
    if abs(x-128)<6 and abs(y-128)<36:return (255,255,255)
    if abs(abs(x-128)-15)<5 and abs(y-128)<19:return (255,255,255)
    return ink
def pixel(x,y):
    samples=[color(x+i/3,y+j/3) for i in range(3) for j in range(3)]
    return bytes(sum(c)//9 for c in zip(*samples))
rows=b''.join(b'\0'+b''.join(pixel(x,y) for x in range(256)) for y in range(256))
Path(__file__).with_name('icon.png').write_bytes(b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',256,256,8,2,0,0,0))+chunk(b'IDAT',zlib.compress(rows))+chunk(b'IEND',b''))
