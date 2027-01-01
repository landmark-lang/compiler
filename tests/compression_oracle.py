"""Independent DEFLATE, zlib and gzip checks shared with the Zstandard test.

Keep this module distinct from Python's compression package, which gzip imports.
"""
import gzip
from pathlib import Path
import random
import struct
import subprocess
import sys
import zlib

MODES = ("raw", "zlib", "gzip")
LIMIT = "COMPRESSION_LIMIT"
INVALID = "COMPRESSION_DATA"


def run(cases):
    """Keep binary inputs out of argv, including NUL bytes and large blocks."""
    argv = [str(Path(sys.argv[1]).resolve())]
    for i, (mode, data, limit) in enumerate(cases):
        path = Path(f"vector-{i}")
        path.write_bytes(data)
        argv.extend([mode, str(path), str(limit)])
    result = subprocess.run(argv, text=True, capture_output=True, timeout=90)
    assert result.returncode == 0 and "Sanitizer" not in result.stderr, result.stderr
    return result.stdout.splitlines()


def raw(data, strategy=zlib.Z_DEFAULT_STRATEGY, level=6):
    encoder = zlib.compressobj(level, zlib.DEFLATED, -15, 8, strategy)
    return encoder.compress(data) + encoder.flush()


def decorated(data):
    """A gzip member with all optional header sections, including FHCRC."""
    header = bytes.fromhex("1f8b081e0000000000ff0300") + b"xxxname\0note\0"
    header += struct.pack("<H", zlib.crc32(header) & 65535)
    return header + raw(data) + struct.pack("<II", zlib.crc32(data), len(data))


def main():
    rng = random.Random(1501)
    repeat = b"Landmark repeated text. " * 500
    noise = bytes(rng.randrange(256) for _ in range(70000))
    vectors = [b"", b"x", b"\0\xff", bytes(range(256)), b"A" * 777, repeat, noise]
    vectors.extend(bytes(rng.randrange(13) for _ in range(n)) for n in (17, 259, 4097))
    encoded = run([("encode", data, 0) for data in vectors])
    assert len(encoded) == 3 * len(vectors)
    checks = []
    for i, data in enumerate(vectors):
        streams = [bytes.fromhex(value) for value in encoded[3*i:3*i + 3]]
        for mode, stream, bits in zip(MODES, streams, (-15, 15, 31)):
            assert zlib.decompress(stream, bits) == data, (mode, i)
            checks.append((mode, stream, len(data), data.hex()))
        if data == repeat:
            assert len(streams[0]) < len(data) // 4
        if data == noise:
            assert streams[0][0] & 6 == 0 and len(streams[0]) <= len(noise) + 10

    assert raw(repeat)[0] & 6 == 4  # dynamic trees
    for mode, stream in [
        ("raw", raw(repeat)), ("raw", raw(repeat, zlib.Z_FIXED)),
        ("raw", raw(repeat, level=0)), ("zlib", zlib.compress(repeat)),
        ("gzip", gzip.compress(repeat)), ("gzip", decorated(repeat)),
        ("gzip", gzip.compress(repeat[:3]) + decorated(repeat[3:])),
    ]:
        checks.extend([(mode, stream, len(repeat), repeat.hex()),
                       (mode, stream, len(repeat) - 1, LIMIT),
                       (mode, stream[:-1], len(repeat), INVALID),
                       (mode, stream + b"\x01", len(repeat), INVALID)])
        if mode != "raw":
            checks.append((mode, stream[:-1] + bytes([stream[-1] ^ 1]), len(repeat), INVALID))
    for index in (3, 24, -8):
        bad = bytearray(decorated(repeat))
        bad[index] ^= 128
        checks.append(("gzip", bad, len(repeat), INVALID))
    checks.extend([
        ("raw", b"\x07", 100, INVALID),  # reserved block
        ("raw", b"\x01\x01\0\0\0x", 100, INVALID),  # invalid stored length
        ("raw", b"\x03\x02\0", 100, INVALID),  # reference before history
        ("raw", b"\x05\0\0\0\0", 100, INVALID),  # empty code-length tree
        ("raw", b"\x03\0", -1, LIMIT),
        ("zlib", b"\x78\x20" + bytes(16), 100, INVALID),  # FDICT
        ("gzip", b"", 100, INVALID),
    ])
    for data in (noise[:600], repeat, bytes(range(255)) * 6):
        stream = raw(data)
        for n in (1, 2, 3, len(stream) // 2):
            checks.append(("raw", stream[:n], len(data), INVALID))
    results = run([item[:3] for item in checks])
    assert len(results) == len(checks), (len(results), len(checks))
    for i, (line, (mode, data, limit, expected)) in enumerate(zip(results, checks)):
        assert line == expected, (i, mode, len(data), limit, line[:40], expected[:40])
    print("ok")


if __name__ == "__main__":
    main()
