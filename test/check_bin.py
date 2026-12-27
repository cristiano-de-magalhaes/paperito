#!/usr/bin/env python3
"""Reads dist/Paperito-PaperS3.bin with the same rules as M5Launcher's readSdInstallImage()."""
import struct, sys, hashlib
d = open(sys.argv[1], "rb").read(); u = lambda o: struct.unpack_from("<I", d, o)[0]
assert d[0x8000:0x8003] == b"\xaa\x50\x01", "no partition table at 0x8000"
def image(o):
    """Size of the ESP image at o, checking checksum and SHA-256."""
    assert d[o] == 0xE9; n = d[o+1]; p = o + 24; ck = 0xEF
    chip = struct.unpack_from("<H", d, o+12)[0]; assert chip == 9, "not ESP32-S3"
    for _ in range(n):
        l = u(p+4); 
        for b in d[p+8:p+8+l]: ck ^= b
        p += 8 + l
    p = o + ((p - o) | 15); assert d[p] == ck; p += 1
    assert not d[o+23] or hashlib.sha256(d[o:p]).digest() == d[p:p+32]
    return p + 32 * d[o+23] - o
for i in range(0x8000, 0x8C00, 32):
    if d[i:i+2] != b"\xaa\x50": break
    t, s, off, size = d[i+2], d[i+3], u(i+4), u(i+8); name = d[i+12:i+28].rstrip(b"\0").decode()
    if t == 0 and s in (0, 0x10, 0x20):
        m = image(off); print(f"app '{name}': {m} bytes at {off:#x}, partition {size:#x}, {m/size:.1%}"); assert m <= size
    elif t == 1 and s in (0x82, 0x83):
        h = d[off:off+16]; empty = not h or h == b"\xff"*16 or h == b"\0"*16
        got = 0x70000 if empty and size <= 0xC00000 else size if name != "spiffs" and size > 0x70000 else 0x70000
        print(f"data '{name}': empty={empty}, copies {min(size, len(d)-off)} bytes, Launcher creates {got//1024} KB"); assert got == size
        try:
            from littlefs import LittleFS
        except ImportError: continue
        fs = LittleFS(block_size=4096, block_count=size//4096, name_max=64, mount=False)
        fs.context.buffer = bytearray(d[off:off+size].ljust(size, b"\xff")); fs.mount(); print("  files:", fs.listdir("/"))
    else: print(f"other '{name}': type {t}/{s:#x} at {off:#x}")
print("OK", len(d), "bytes")
