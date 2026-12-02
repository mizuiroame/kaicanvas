"""The PDF as poppler draws it (a PPM) against the CPU's picture of the same page (the PNG export.c writes:
8-bit RGB, no filters): the share of pixels off by more than a little, which antialiasing explains.
  python3 pdfcompare.py poppler.ppm sample.png"""
import sys
import zlib

TOLERANCE = 64      # Of a channel, 0-255: edges are drawn a bit differently.
MOST_OFF = 0.01     # Share of the pixels.


def ppm(path):
    data = open(path, "rb").read()
    fields, at = [], 0
    while len(fields) < 4:
        while data[at:at + 1].isspace():
            at += 1
        end = at
        while not data[end:end + 1].isspace():
            end += 1
        fields.append(data[at:end])
        at = end
    assert fields[0] == b"P6" and fields[3] == b"255"
    return int(fields[1]), int(fields[2]), data[at + 1:]


def png(path):
    data = open(path, "rb").read()
    at, idat, w, h = 8, b"", 0, 0
    while at < len(data):
        n = int.from_bytes(data[at:at + 4], "big")
        kind, body = data[at + 4:at + 8], data[at + 8:at + 8 + n]
        if kind == b"IHDR":
            w, h = int.from_bytes(body[:4], "big"), int.from_bytes(body[4:8], "big")
        elif kind == b"IDAT":
            idat += body
        at += 12 + n
    raw = zlib.decompress(idat)
    rows = [raw[y * (1 + w * 3) + 1:(y + 1) * (1 + w * 3)] for y in range(h)]
    assert all(raw[y * (1 + w * 3)] == 0 for y in range(h))
    return w, h, b"".join(rows)


def main():
    pw, ph, a = ppm(sys.argv[1])
    cw, ch, b = png(sys.argv[2])
    assert abs(pw - cw) <= 1 and abs(ph - ch) <= 1, f"sizes {pw}x{ph} and {cw}x{ch}"
    w, h = min(pw, cw), min(ph, ch)
    off = inked = 0
    for y in range(h):
        ra, rb = a[y * pw * 3:(y * pw + w) * 3], b[y * cw * 3:(y * cw + w) * 3]
        for i in range(0, w * 3, 3):
            if max(abs(ra[i + k] - rb[i + k]) for k in range(3)) > TOLERANCE:
                off += 1
            if min(rb[i:i + 3]) < 250:
                inked += 1
    share = off / (w * h)
    print(f"pdfcompare: {w}x{h}, {inked} pixels inked, {off} off ({share * 100:.3f} %)")
    sys.exit(0 if share <= MOST_OFF and inked > 1000 else 1)


main()
