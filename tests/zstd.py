"""Cross-check Landmark frames against the independent Zstandard CLI."""
import random
import struct
import subprocess

from compression_oracle import INVALID, LIMIT, run

MAGIC = bytes.fromhex("28b52ffd")
STREAM = MAGIC + b"\x00\x00"  # 1 KiB window, no content size


def oracle(data, *args):
    """Use stdin to exercise streaming headers without a declared size."""
    return subprocess.run(
        ["zstd", "-q", "-c", *args], input=data, capture_output=True, check=True, timeout=30
    ).stdout


def block(payload, last=True, kind=2):
    """Wrap exact sequence or literal bit patterns in a block header."""
    header = (len(payload) << 3) | (kind << 1) | int(last)
    return header.to_bytes(3, "little") + payload


def literals(data, count, flags):
    """Three-byte header for small compressed or treeless literal sections."""
    return (flags | count << 4 | len(data) << 14).to_bytes(3, "little") + data + b"\0"


def check(cases):
    """Require a complete result or the specific failure, never partial bytes."""
    for start in range(0, len(cases), 32):
        batch = cases[start:start + 32]
        lines = run([("zstd", frame, limit) for frame, limit, _ in batch])
        assert len(lines) == len(batch)
        for i, (line, (frame, limit, expected)) in enumerate(zip(lines, batch)):
            assert line == expected, (start + i, frame[:32].hex(), limit, line[:40], expected[:40])


def main():
    rng = random.Random(8878)
    repeated = b"Landmark repeated bytes. " * 11500
    noise = bytes(rng.randrange(256) for _ in range(131073))
    skew = bytes(rng.randrange(11) for _ in range(160000))
    text = b"".join(b"item %d: %s\n" % (i, b"test" * (i % 9)) for i in range(5100))
    samples = [b"", b"\xff", b"\0" * 300, bytes(range(256)), repeated, noise, skew, text]
    samples += [noise[:n] for n in (7, 8, 15, 16, 31, 32, 33, 255, 65791, 65792, 131072)]
    samples += [b"x" * 131073, b"abcde" * 819, noise[:51000] * 2]
    samples += [noise[:131072] + repeated[:6000], b"A" * 131072 + text[:4096]]
    encoded = run([("zstd-encode", data, 0) for data in samples])
    assert len(encoded) == len(samples)
    cases = []
    for data, line in zip(samples, encoded):
        frame = bytes.fromhex(line)
        assert frame.startswith(MAGIC) and frame[4] & 4
        assert oracle(frame, "-d") == data
        assert len(frame) <= len(data) + 32
        if len(data) > 131072:
            assert frame[4] & 32 == 0 and frame[5] == 56  # bounded 128 KiB window
        if data == repeated:
            assert len(frame) < len(data) // 100
        cases.append((frame, len(data), data.hex()))
        cases.append((frame[:-1] + bytes([frame[-1] ^ 1]), len(data), INVALID))

    for data in [b"", b"Z" * 300, repeated, skew, text, noise, bytes(range(256)) * 32]:
        for level in ("-1", "-3", "-12", "-19"):
            frame = oracle(data, level)
            cases.append((frame, len(data), data.hex()))
        known = oracle(data, "--no-check", "--stream-size=" + str(len(data)))
        cases.append((known, len(data), data.hex()))
        if data:
            cases.append((frame, len(data) - 1, LIMIT))
            cases.append((known, len(data) - 1, LIMIT))

    # One explicit distance and then a repeated set of RLE tables.
    first = b"\x08A\x01\x54\x01\x02\x00\x04"
    again = b"\x08B\x01\xfc\x04"
    runs = STREAM + block(first, False) + block(again)
    # Two one-bit Huffman codes followed by a treeless four-stream section.
    tree = literals(b"\x80\x10\x55\x01", 8, 2)
    reuse = literals(b"\x01\0" * 3 + b"\x05" * 4, 8, 7)
    huffman = STREAM + block(tree, False) + block(reuse)
    for frame, data in [(runs, b"AAAABBBB"), (huffman, b"\0\1" * 8),
                        (STREAM + block(b"\x51A\0"), b"A" * 10)]:
        assert oracle(frame, "-d") == data
        cases.append((frame, len(data), data.hex()))

    skip = struct.pack("<II", 0x184D2A5F, 4) + b"meta"
    joined = skip + oracle(b"hello") + skip + bytes.fromhex(encoded[1]) + skip
    cases += [
        (skip, 0, ""),
        (joined, 6, b"hello\xff".hex()),
        (joined, 5, LIMIT),
        (joined, -1, LIMIT),
        (MAGIC + b"\x01\0\x06", 20, "COMPRESSION_DICTIONARY"),
        (MAGIC + b"\xe0" + b"\xff" * 8, 100, LIMIT),
        (MAGIC + b"\xe0" + struct.pack("<Q", 1) + block(b"x", kind=0), 1, "78"),
    ]
    bad = [
        b"", skip[:-1], joined + b"!", STREAM, MAGIC + b"\x08",
        MAGIC + b"\x20\x03" + block(b"AB", kind=0),  # declared size mismatch
        STREAM + block(b"", kind=3),  # reserved block type
        STREAM + block(bytes(1025), kind=0),  # window exceeded
        STREAM + block(again), runs + STREAM + block(again),  # stale FSE tables
        STREAM + block(reuse), huffman + STREAM + block(reuse),  # stale tree
        STREAM + block(literals(b"\x80\xf0\x01", 4, 2)),  # invalid weights
        STREAM + block(literals(b"\x80\x10\x00", 4, 2)),  # no end marker
        STREAM + block(b"\x00\x01\x54\x00\x02\x00\x04"),  # no history
        STREAM + block(first[:-1] + b"\0"),  # missing sequence stop bit
        STREAM + block(first[:3] + b"\x55" + first[4:]),  # reserved mode bit
        STREAM + block(b"\x00\x01\xa8\xff"),  # excessive FSE accuracy
        STREAM + block(b"\x08A\x01\x94\x10\x00\x02\x00\x04"),  # incomplete table
        STREAM + block(b"\x00\x01\x54\x24\x01\x01\x01"),  # invalid literal code
        STREAM + block(b"\x00\x00\xff"),  # trailing sequence bytes
    ]
    small = oracle(b"abacabadabacaba" * 300)
    bad += [small[:n] for n in range(len(small))]
    cases += [(frame, 1000000, INVALID) for frame in bad]
    check(cases)
    print("ok")


if __name__ == "__main__":
    main()
