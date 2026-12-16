"""The Wii U file formats this mod reads: Yaz0 compression, SARC archives and MSBT text."""
import struct


def yaz0(d):
    if d[:4] != b"Yaz0":
        return d
    size, out, i = struct.unpack_from(">I", d, 4)[0], bytearray(), 16
    while len(out) < size:
        code = d[i]
        i += 1
        for bit in range(7, -1, -1):
            if len(out) >= size:
                break
            if code >> bit & 1:
                out.append(d[i])
                i += 1
                continue
            a = d[i] << 8 | d[i + 1]
            i += 2
            n, back = a >> 12, (a & 0xFFF) + 1
            if n:
                n += 2
            else:
                n = d[i] + 0x12
                i += 1
            start = len(out) - back
            if back >= n:
                out += out[start:start + n]
            else:
                piece = bytes(out[start:])
                out += (piece * (n // back + 1))[:n]
    return bytes(out)


def sarc(d):
    d = yaz0(d)
    if d[:4] != b"SARC":
        return {}
    data, = struct.unpack_from(">I", d, 12)
    count, = struct.unpack_from(">H", d, 0x1A)
    names, files = 0x20 + count * 16 + 8, {}
    for i in range(count):
        h, attr, start, end = struct.unpack_from(">4I", d, 0x20 + i * 16)
        at = names + (attr & 0xFFFFFF) * 4
        name = d[at:d.index(b"\0", at)].decode() if attr >> 24 else "%08X" % h
        files[name] = d[data + start:data + end]
    return files


def _sections(d):
    at = 0x20
    while at + 16 <= len(d):
        size, = struct.unpack_from(">I", d, at + 4)
        yield d[at:at + 4], at, d[at + 16:at + 16 + size]
        at = (at + 16 + size + 15) & ~15


def msbt(d):
    """{label: UTF-16 big-endian bytes, with the ending zero}"""
    labels, texts = {}, []
    for magic, _, b in _sections(d):
        if magic == b"LBL1":
            for k in range(struct.unpack_from(">I", b)[0]):
                count, at = struct.unpack_from(">II", b, 4 + k * 8)
                for _ in range(count):
                    n = b[at]
                    labels[struct.unpack_from(">I", b, at + 1 + n)[0]] = b[at + 1:at + 1 + n].decode()
                    at += 5 + n
        elif magic == b"TXT2":
            count, = struct.unpack_from(">I", b)
            at = [*struct.unpack_from(">%dI" % count, b, 4), len(b)]
            texts = [b[at[k]:at[k + 1]] for k in range(count)]
    return {labels[i]: t for i, t in enumerate(texts) if i in labels}


def msbt_replace(d, changes):
    """The same file with the texts in `changes` ({label: str}) replaced."""
    out, order = bytearray(d[:0x20]), {}
    for magic, at, b in _sections(d):
        if magic == b"LBL1":
            order = {name: i for i, name in enumerate(msbt(d))}
        if magic == b"TXT2":
            texts = list(msbt(d).values())
            for label, text in changes.items():
                texts[order[label]] = text.encode("utf-16-be") + b"\0\0"
            if struct.unpack_from(">I", b)[0] != len(texts):
                raise ValueError("a text has no label")
            offsets, pos = [], 4 + 4 * len(texts)
            for t in texts:
                offsets.append(pos)
                pos += len(t)
            b = struct.pack(">%dI" % (len(texts) + 1), len(texts), *offsets) + b"".join(texts)
        out += magic + struct.pack(">I", len(b)) + d[at + 8:at + 16] + b
        out += b"\xAB" * (-len(out) % 16)
    out[0x12:0x16] = struct.pack(">I", len(out))
    return bytes(out)


if __name__ == "__main__":  # self-check, with a message.msbt: python nintendo.py FILE
    import sys
    original = open(sys.argv[1], "rb").read()
    assert msbt_replace(original, {}) == original
    changed = msbt(msbt_replace(original, {"PaMovieBtn_00": "Archipelago"}))
    assert changed.pop("PaMovieBtn_00").decode("utf-16-be") == "Archipelago\0"
    expected = msbt(original)
    del expected["PaMovieBtn_00"]
    assert changed == expected
    print("ok")
