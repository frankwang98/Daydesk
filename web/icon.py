"""Generate opaque Daydesk PNG icons without external image dependencies."""
import math, struct, sys, zlib
from pathlib import Path

def dist(x,y,a,b,c,d):
    t=max(0,min(1,((x-a)*(c-a)+(y-b)*(d-b))/((c-a)**2+(d-b)**2)))
    return math.hypot(x-a-t*(c-a),y-b-t*(d-b))

def generate(n, path):
    rows=[]
    for py in range(n):
        row=bytearray([0])
        for px in range(n):
            x,y=(px+.5)*128/n,(py+.5)*128/n
            col=(23,43,67)
            if min(dist(x,y,30,38,98,38),dist(x,y,30,90,98,90))<2.5:col=(113,144,170)
            if min(dist(x,y,30,64,40,74),dist(x,y,40,74,60,52))<4:col=(66,214,173)
            if dist(x,y,72,64,98,64)<3.5:col=(240,246,252)
            row.extend(col)
        rows.append(row)
    def chunk(kind,data):
        return struct.pack(">I",len(data))+kind+data+struct.pack(">I",zlib.crc32(kind+data)&0xffffffff)
    path.write_bytes(b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack(">IIBBBBB",n,n,8,2,0,0,0))+chunk(b'IDAT',zlib.compress(b"".join(rows),9))+chunk(b'IEND',b''))
for size in (192,512):generate(size,Path(sys.argv[1])/f"icon-{size}.png")
