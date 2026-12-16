#!/usr/bin/env python3
"""Writes a tiny synthetic character (fixture.foit / .art / .art-pt + two palettes) for the ZGirlsSDK extractor tests.

No game data is involved: the pixels are patterns.  The files follow the layout ZGirlsLoader's src/core/art.cpp reads, with five frames that cover
every branch of the decoder:
  0  .art     tag 0x3A  2x2 cells, 3 stored (mask 0b0111)         -> sprites
  1  .art     tag 0xBA  1x1 cell                                  -> siluetas
  2  .art-pt  tag 0x3A  2x1 cells, 2 stored                       -> extras
  3  .art     tag 0x7A  1x1 cell (odd tone rows interpolated)     -> sprites
  4  .art-pt  tag 0xFA  1x1 cell                                  -> extras (the file decides, not the silhouette bit)
plus a decoy 0x41 byte in the .foit that must be skipped.   usage: gen_art_fixture.py <out dir>
"""
import os
import struct
import sys


def rle(data: bytes) -> bytes:
    out = bytearray()
    lit = bytearray()

    def flush():
        while lit:
            chunk = lit[:128]
            del lit[:128]
            out.append(len(chunk) - 1)
            out.extend(chunk)

    i, n = 0, len(data)
    while i < n:
        j = i
        while j < n and data[j] == data[i]:
            j += 1
        run = j - i
        if run >= 4:
            flush()
            v = data[i]
            while run > 0:
                take = min(run, 0xFFFFFF)
                if take <= 125:
                    out.extend([0x80 | (take - 1), v])
                elif take <= 255:
                    out.extend([0xFD, take, v])
                elif take <= 65535:
                    out.extend([0xFE, take >> 8, take & 255, v])
                else:
                    out.extend([0xFF, take >> 16, (take >> 8) & 255, take & 255, v])
                run -= take
        else:
            lit.extend(data[i:j])
        i = j
    flush()
    return bytes(out)


def planes(k: int, n: int):
    """normal, grad, band planes of a frame with n stored cells: strips of n*16 x 16 bytes."""
    sw = n * 16
    normal = bytearray(sw * 16)
    grad = bytearray(sw * 16)
    band = bytearray(sw * 16)
    for y in range(16):
        for x in range(sw):
            cell = x // 16
            lx = x % 16
            inside = (lx - 8) ** 2 + (y - 8) ** 2 <= 49 - cell * 3
            band[y * sw + x] = 0 if not inside else (1 + (cell + k + (lx // 4)) % 6)
            if y in (0, 15) or lx in (0, 15):
                band[y * sw + x] = 0   # an outline layer
            line = (y * 7 // 16) if band[y * sw + x] == 0 else (y // 6)
            tone = (lx * 2 + y + k * 3) % 32
            grad[y * sw + x] = ((line & 7) << 5) | tone
            normal[y * sw + x] = (x * 5 + y * 3 + k) & 0xFF
    if k == 0:   # long runs of every kind (FD and FE forms)
        for x in range(0, 260):
            normal[x] = 0
        for x in range(300, 520):
            grad[x] = 0x21
    return bytes(normal), bytes(grad), bytes(band)


def build():
    # (pre, w, h, n, tag, stored cells)
    frames = [
        (5, 2, 2, 3, 0x3A, [0, 1, 2]),
        (5, 1, 1, 1, 0xBA, [0]),
        (4, 2, 1, 2, 0x3A, [0, 1]),
        (5, 1, 1, 1, 0x7A, [0]),
        (4, 1, 1, 1, 0xFA, [0]),
    ]
    art = bytearray(b"ART0")
    pt = bytearray(b"PT00")
    foit = bytearray(16)
    for k, (pre, w, h, n, tag, cells) in enumerate(frames):
        nrm, gr, bd = planes(k, n)
        blobs = [rle(nrm), rle(gr), rle(bd)]
        dst = art if pre == 5 else pt
        off = len(dst)
        for b in blobs:
            dst.extend(b)
        mask = bytearray((w * h + 7) // 8)
        for c in cells:
            mask[c >> 3] |= 1 << (c & 7)
        foit.extend(b"\x00\x00\x00")
        foit.extend(struct.pack("<II", 100 + k, 200 + k))
        foit.extend(bytes([pre, 0]) + b"\x41")
        foit.extend(struct.pack("<HHHH", w * h, w, h, n))
        foit.append(tag)
        foit.extend(mask)
        foit.extend(struct.pack("<IIII", off, len(blobs[0]), len(blobs[1]), len(blobs[2])))
        if k == 1:   # a marker that looks like a record but is not one (bad cell count): the scanner must move on
            foit.extend(b"\x00\x00\x05\x00\x41\x09\x00\x01\x00\x01\x00\x00\x00\x3A\x01\x02\x03\x04\x05\x06\x07\x08")
    return bytes(foit), bytes(art), bytes(pt)


def palette(shift: int) -> bytes:
    tones, bands = 16, 8
    px = bytearray()
    for b in range(bands):
        for t in range(tones):
            r = (b * 37 + t * 9 + shift) % 256
            g = (b * 91 + t * 5 + shift * 2) % 256
            bl = (b * 53 + t * 13 + shift * 3) % 256
            a = 0 if (b == 3 and t < 8) else 255   # a few colours that do not take the stage's light
            px.extend(struct.pack("<I", (a << 24) | (r << 16) | (g << 8) | bl))
    hdr = struct.pack("<4sIIIIIII", b"DDS ", 124, 0x100F, bands, tones, tones * 4, 0, 1)
    hdr += bytes(44)   # reserved
    hdr += struct.pack("<IIIIIIII", 32, 0x41, 0, 32, 0xFF0000, 0xFF00, 0xFF, 0xFF000000)
    hdr += struct.pack("<IIIII", 0x1000, 0, 0, 0, 0)
    assert len(hdr) == 128, len(hdr)
    return hdr + bytes(px)


if __name__ == "__main__":
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    foit, art, pt = build()
    for name, data in (("fixture.foit", foit), ("fixture.art", art), ("fixture.art-pt", pt), ("fixture_1p.dds", palette(0)), ("fixture_2p.dds", palette(40))):
        with open(os.path.join(out, name), "wb") as f:
            f.write(data)
    print("wrote", out)
