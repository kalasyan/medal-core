"""Applies an IPS patch. usage: ips.py ROM PATCH OUT"""
import sys


def apply(rom, p):
    if p[:5] != b"PATCH":
        raise ValueError("not an IPS patch")
    out, i = bytearray(rom), 5
    while p[i:i + 3] != b"EOF":
        at, n = int.from_bytes(p[i:i + 3], "big"), int.from_bytes(p[i + 3:i + 5], "big")
        i += 5
        if n:
            data = p[i:i + n]
            i += n
        else:
            data = p[i + 2:i + 3] * int.from_bytes(p[i:i + 2], "big")
            i += 3
        if len(out) < at:
            out += b"\0" * (at - len(out))
        out[at:at + len(data)] = data
    return bytes(out)


if __name__ == "__main__":
    open(sys.argv[3], "wb").write(apply(open(sys.argv[1], "rb").read(), open(sys.argv[2], "rb").read()))
