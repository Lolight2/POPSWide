"""Validate ordered PS1 memory codes; never guess unknown dialects or opcodes.

The compact representation is the original two u32 words, in original order.
Implementation is original; semantics reference chtdb/cheat-format.txt and the
upstream interpreter (see docs/ECOSYSTEM.md). No upstream interpreter code copied.
"""
from __future__ import annotations
import struct

RAM_SIZE = 0x200000
MAX_CODES = 512
WIDTHS = {0x30: 1, 0x31: 1, 0x32: 1, 0x80: 2, 0x81: 2, 0x82: 2,
          0x90: 4, 0x91: 4, 0x92: 4, 0xA6: 2, 0xA7: 2, 0xA8: 1,
          0xA4: 4, 0xC0: 2, 0xC3: 1, 0xC4: 1, 0xC5: 2, 0xC6: 2,
          **{op: 4 for op in range(0xA0, 0xA4)},
          **{op: 2 for op in range(0xD0, 0xD4)},
          **{op: 1 for op in range(0xE0, 0xE4)}}
CONDITIONS = set(range(0xA0, 0xA4)) | set(range(0xD0, 0xD4)) | set(range(0xE0, 0xE4))
BLOCKS = {0xA4, 0xC0, 0xC3, 0xC4, 0xC5, 0xC6}
WRITES = {0x30, 0x31, 0x32, 0x80, 0x81, 0x82, 0x90, 0x91, 0x92, 0xA6, 0xA7, 0xA8}


def validate(codes: list[tuple[int, int]], dialect="Gameshark") -> list[str]:
    issues = []
    if not 1 <= len(codes) <= MAX_CODES:
        issues.append("code count outside 1..512")
    if dialect not in ("Gameshark", "CWCheat"):
        issues.append("unrecognized dialect: " + dialect)
    for i, (word, value) in enumerate(codes):
        op, at = word >> 24, word & 0xFFFFFF
        if not 0 <= word <= 0xFFFFFFFF or not 0 <= value <= 0xFFFFFFFF:
            issues.append(f"line {i+1}: operand overflow"); continue
        if op == 0:
            if word != 0 or value not in (0, 0xFFFF):
                issues.append(f"line {i+1}: unsupported non-separator NOP")
            continue
        if dialect == "CWCheat" and (op not in (0x30, 0x80, 0xD0, 0x90)):
            issues.append(f"line {i+1}: unverified CWCheat POPS opcode {op:02X}"); continue
        if dialect == "CWCheat" and op == 0x90: op = 0xD1
        width = WIDTHS.get(op)
        if width is None:
            issues.append(f"line {i+1}: unsupported opcode {op:02X}"); continue
        if at % width or at + width > RAM_SIZE:
            issues.append(f"line {i+1}: unaligned/outside 2 MiB RAM")
        limit = 0xFFFFFFFF if width == 4 or op in (0xA6, 0xA7) else (0xFFFF if op == 0xA8 else (1 << (width*8))-1)
        if value > limit:
            issues.append(f"line {i+1}: operand too wide for {op:02X}")
        if op in CONDITIONS and i + 1 == len(codes):
            issues.append(f"line {i+1}: dangling conditional")
    return issues


def normalize(codes, dialect="Gameshark"):
    issues = validate(codes, dialect)
    if issues: raise ValueError("; ".join(issues))
    return [((word & 0xFFFFFF) | 0xD1000000 if dialect == "CWCheat" and word >> 24 == 0x90 else word, value)
            for word, value in codes]


def guarded_only(codes):
    """All writes carry restorable source comparisons; still NOT revision proof."""
    return any(w >> 24 in (0xA7, 0xA8) for w, _ in codes) and all(
        w >> 24 not in WRITES or w >> 24 in (0xA7, 0xA8) for w, _ in codes)


def encode(codes):
    return b"".join(struct.pack("<II", *c) for c in normalize(codes))
