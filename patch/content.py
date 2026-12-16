"""The main menu's Bonus Videos button as the Archipelago button: its text and its picture, made from your own game files."""
import math
import os
import struct
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "tools"))
from nintendo import msbt_replace, sarc, yaz0  # noqa: E402

ICON = "lyt_root/timg/MovieIcon_00^t.bflim"
SIDE = 64


def store_yaz0(d):
    """Yaz0 without compression."""
    return b"Yaz0" + struct.pack(">I8x", len(d)) + b"".join(b"\xFF" + d[i:i + 8] for i in range(0, len(d), 8))


def logo():
    """Brightness and opacity of each pixel: Archipelago's six discs, with the dark outline the menu's icons have."""
    # centre, and the discs that take a bite out of this one, in a 512 pixel picture
    discs = [((256, 101), (1, 2)), ((111, 183), (3,)), ((401, 183), (4,)), ((111, 325), (5,)), ((401, 325), (5,)),
             ((256, 411), ())]
    zoom, light, solid = 512 / 54, [], []
    for py in range(SIDE):
        for px in range(SIDE):
            x, y = (px + 0.5 - SIDE / 2) * zoom + 256, (py + 0.5 - SIDE / 2) * zoom + 256
            edge = [100 - math.hypot(x - cx, y - cy) for (cx, cy), _ in discs]
            inside = max(min([edge[i]] + [-edge[j] - 22 for j in over]) for i, (_, over) in enumerate(discs))
            light.append(min(max(inside / zoom + 0.5, 0), 1))
            solid.append(min(max(max(edge) / zoom + 3.5, 0), 1))
    return light, solid


def bc4(values):
    """A 4x4 block between full and zero: 8 steps."""
    codes = 0
    for i, v in enumerate(values):
        step = round((1 - v) * 7)  # 0 is full, 7 is zero
        codes |= (0 if step == 0 else 1 if step == 7 else step + 1) << 3 * i
    return b"\xFF\x00" + codes.to_bytes(6, "little")


def icon(original):
    """The same 64x64 BC5 picture file with Archipelago's logo, laid out as the console's GPU tiles it."""
    width, height, _, kind = struct.unpack_from(">HHHB", original, len(original) - 0xC)
    if (len(original), width, height, kind) != (8232, SIDE, SIDE, 0x11):
        raise ValueError("unexpected icon")
    out, (light, solid) = bytearray(original), logo()
    for by in range(SIDE // 4):
        for bx in range(SIDE // 4):
            at = [(by * 4 + i // 4) * SIDE + bx * 4 + i % 4 for i in range(16)]
            block = bc4([light[a] for a in at]) + bc4([solid[a] for a in at])
            small = (by & 1 | (bx & 1) << 1 | (bx >> 1 & 1) << 2 | (bx >> 2 & 1) << 3 | (by >> 1 & 1) << 4 | (by >> 2 & 1) << 5) * 16
            pipe, bank = (by ^ bx) >> 3 & 1, bx >> 3 & 1
            to = (small & ~0xFF) << 3 | bank << 9 | pipe << 8 | small & 0xFF
            out[to:to + 16] = block
    return bytes(out)


def make(content, out):
    """Write the changed files below `out`, with the same paths as in the game's content folder."""
    def write(path, data):
        path = os.path.join(out, path)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "wb") as f:
            f.write(data)

    def read(path):
        with open(os.path.join(content, path), "rb") as f:
            return f.read()

    for language in ("English", "French", "Spanish"):
        path = f"US/{language}/message.msbt"
        write(path, msbt_replace(read(path), {"PaMovieBtn_00": "Archipelago"}))
    path = "Common/layout/Common.szs"
    archive = yaz0(read(path))
    old = sarc(archive)[ICON]
    if archive.count(old) != 1:
        raise ValueError("the Bonus Videos icon was not found")
    write(path, store_yaz0(archive.replace(old, icon(old))))


if __name__ == "__main__":  # python content.py CONTENT_FOLDER OUT_FOLDER
    make(*sys.argv[1:])
    with open(os.path.join(sys.argv[2], "Common/layout/Common.szs"), "rb") as f:
        assert sarc(f.read())[ICON] != b""
    print("ok")
