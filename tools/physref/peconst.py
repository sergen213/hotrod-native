#!/usr/bin/env python3
"""Read float/double constants from an original PE at given VAs.
usage: peconst.py <binary> <hexaddr>... (prints f32 and f64 interpretation)"""
import struct, sys, pefile

def reader(path):
    pe = pefile.PE(path, fast_load=True)
    base = pe.OPTIONAL_HEADER.ImageBase
    def rd(va, n):
        return pe.get_data(va - base, n)
    return rd

if __name__ == "__main__":
    rd = reader(sys.argv[1])
    for a in sys.argv[2:]:
        va = int(a, 16)
        b = rd(va, 8)
        print(f"{va:08x} f32={struct.unpack('<f', b[:4])[0]!r:<14} f64={struct.unpack('<d', b)[0]!r:<24} i32={struct.unpack('<i', b[:4])[0]}")
