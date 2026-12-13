"""Strict, attribution-preserving PS1 widescreen code inventory.

Third-party patch bodies are never bundled by this repository. Outputs go in
generated/ (gitignored) and are candidates, not hardware-ready patches.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import re
import struct
from pathlib import Path

SERIAL = re.compile(r"(?:SCUS|SCES|SCPS|SLUS|SLES|SLPS|SLPM|SLUS|SCED|SCZS|PAPX|PCPX)[-_]?\d{5}", re.I)
CODE = re.compile(r"^([0-9A-Fa-f]{8})\s+([0-9A-Fa-f]{4,8})$")
WIDE = re.compile(r"wide\s*screen|16\s*[:x/]\s*9|21\s*[:x/]\s*9|20\s*[:x/]\s*9", re.I)
REVISION = re.compile(r"[_-]([0-9A-Fa-f]{16})\.cht$", re.I)


def serial_for(path: Path, text: str) -> str | None:
    hit = SERIAL.search(path.name) or SERIAL.search(text[:512])
    if not hit:
        return None
    raw = hit.group().upper().replace("_", "-")
    return raw if "-" in raw else raw[:4] + "-" + raw[4:]


def split_sections(text: str) -> list[dict]:
    sections: list[dict] = []
    current: dict | None = None
    for number, original in enumerate(text.splitlines(), 1):
        line = original.strip()
        if line.startswith("[") and line.endswith("]"):
            current = {"name": line[1:-1], "metadata": {}, "lines": [], "start_line": number}
            sections.append(current)
            continue
        if current is None or not line:
            continue
        if line.startswith(("#", ";", "//")):
            continue
        line = re.split(r"\s+(?://|#|;)", line, maxsplit=1)[0].strip()
        if "=" in line and not CODE.fullmatch(line):
            key, value = line.split("=", 1)
            current["metadata"].setdefault(key.strip(), []).append(value.strip())
        else:
            current["lines"].append((number, line))
    return sections


def parse_cwcheat(text: str) -> list[dict]:
    sections: list[dict] = []
    current: dict | None = None
    game_serial, game_title = None, None
    for number, original in enumerate(text.splitlines(), 1):
        line = original.strip()
        if line.startswith("_S "):
            game_serial = serial_for(Path(""), line[3:])
            game_title = None
            current = None
        elif line.startswith("_G "):
            game_title = line[3:]
        elif line.startswith(("_C0 ", "_C1 ")):
            current = {"name": line[4:], "metadata": {"Type": ["CWCheat"],
                       "Activation": ["Repeated"],
                       "DefaultEnabled": ["1" if line.startswith("_C1") else "0"],
                       "GameTitle": [game_title]}, "serial": game_serial,
                       "lines": [], "start_line": number}
            sections.append(current)
        elif line.startswith("_L ") and current is not None:
            current["lines"].append((number, line[3:].replace("0x", "")))
    return sections


def classify(word: str, value: str, dialect: str) -> tuple[str, str, int | None, int]:
    op = word[:2].upper()
    address = int(word[2:], 16)
    val = int(value, 16)
    if dialect == "Gameshark" and word == "00000000" and val == 0xFFFF:
        return "block_end", "DuckStation master-code terminator", None, val
    if address >= 0x200000:
        return "unsupported", "outside 2 MiB PS1 RAM", address, val
    if dialect == "CWCheat" and op == "90":
        return "translate", "TempAR POPS 16-bit not-equal condition", address, val
    if dialect == "CWCheat" and op.startswith("A"):
        return "unsupported", "A-family is not CWCheat POPS syntax", address, val
    if op == "A7" and len(value) == 8 and address % 2 == 0:
        return "translate", "conditional 16-bit write with restore", address, val
    if op == "A8" and len(value) == 4:
        return "translate", "conditional 8-bit write with restore", address, val
    if op == "A4" and len(value) == 8 and address % 4 == 0:
        return "translate", "32-bit block condition", address, val
    if op == "D0" and len(value) == 4 and address % 2 == 0:
        return "translate", "16-bit next-code condition", address, val
    direct_ops = ("80", "30") if dialect == "CWCheat" else ("80", "30", "90")
    if op in direct_ops and ((op == "90" and len(value) == 8) or
                             (op == "80" and len(value) == 4) or
                             (op == "30" and len(value) == 4 and value[:2] == "00")):
        align = {"30": 1, "80": 2, "90": 4}[op]
        if address % align == 0:
            return "direct", "unconditional write; requires independent expected-value guard", address, val
    return "unsupported", "opcode or operand shape not implemented", address, val


def parse_file(path: Path, root: Path) -> list[dict]:
    raw = path.read_bytes()
    text = raw.decode("utf-8-sig", errors="replace")
    sections = parse_cwcheat(text) if "_C0 " in text or "_C1 " in text else split_sections(text)
    serial = serial_for(path, text)
    revision_match = REVISION.search(path.name)
    revision_hint = revision_match.group(1).upper() if revision_match else None
    result = []
    for section in sections:
        meta = section["metadata"]
        section_serial = section.get("serial", serial)
        if not WIDE.search(section["name"] + " " + " ".join(meta.get("Description", []))):
            continue
        codes = []
        issues = []
        for number, line in section["lines"]:
            match = CODE.fullmatch(line)
            if not match:
                codes.append({"line": number, "raw": line, "class": "unsupported", "reason": "malformed code"})
                issues.append(f"line {number}: malformed code")
                continue
            word, value = match.groups()
            category, reason, address, val = classify(word.upper(), value.upper(),
                                                       meta.get("Type", ["Gameshark"])[0])
            codes.append({"line": number, "word": word.upper(), "value": value.upper(),
                          "class": category, "reason": reason, "address": address})
            if category == "unsupported":
                issues.append(f"line {number}: {reason}")
        activation = meta.get("Activation", ["unspecified"])[0]
        if activation not in ("EndFrame", "Manual", "Repeated"):
            issues.append(f"unsupported activation: {activation}")
        typ = meta.get("Type", ["Gameshark"])[0]
        if typ not in ("Gameshark", "CWCheat"):
            issues.append(f"unsupported type: {typ}")
        display = {k: v for k, v in meta.items() if k in
                   ("OverrideAspectRatio", "DisableWidescreenRendering", "Enable8MBRAM", "OverrideCPUOverclock")}
        if display:
            issues.append("emulator-specific settings require separate POPS display review")
        if not section_serial:
            issues.append("no disc serial; supply verified mapping before deployment")
        if not codes:
            issues.append("no code body")
        if "Option" in meta or "OptionRange" in meta:
            issues.append("user-selected values require translation")
        writes = {}
        for code in codes:
            if code["class"] == "direct":
                at = code["address"]
                if at in writes and writes[at] != code["value"]:
                    issues.append(f"potential conflicting direct writes at 0x{at:06X}")
                writes[at] = code["value"]
        kinds = {code["class"] for code in codes}
        status = "unsupported" if ("unsupported" in kinds or not codes or
                                   activation not in ("EndFrame", "Manual", "Repeated") or
                                   typ not in ("Gameshark", "CWCheat") or
                                   "Option" in meta or "OptionRange" in meta) else (
                                       "translation_required" if "translate" in kinds or "block_end" in kinds
                                       else "direct_candidate")
        result.append({"serial": section_serial, "name": section["name"], "author": meta.get("Author", [None])[0],
                       "description": meta.get("Description", [None])[0], "activation": activation,
                       "type": typ, "display_settings": display, "metadata": meta,
                       "source": str(path.relative_to(root)).replace("\\", "/"),
                       "source_sha256": hashlib.sha256(raw).hexdigest(), "revision_hint": revision_hint,
                       "status": status, "issues": issues, "codes": codes})
    return result


def inventory(root: Path) -> dict:
    patches = []
    for path in sorted(root.rglob("*")):
        if path.is_file() and path.suffix.lower() in (".cht", ".ini", ".db"):
            patches.extend(parse_file(path, root))
    seen = {}
    for patch in patches:
        key = (patch["serial"], patch["revision_hint"],
               tuple((c.get("word"), c.get("value")) for c in patch["codes"]))
        if key in seen:
            patch["issues"].append("duplicate code body: " + seen[key])
        else:
            seen[key] = patch["source"]
    counts = {}
    for patch in patches:
        counts[patch["status"]] = counts.get(patch["status"], 0) + 1
    writes = {}
    for patch in patches:
        if not patch["serial"]:
            continue
        for code in patch["codes"]:
            if code["class"] not in ("direct", "translate") or code["address"] is None:
                continue
            op = code.get("word", "")[:2]
            if op not in ("30", "80", "90", "A7", "A8"):
                continue
            if op == "90" and patch["type"] == "CWCheat":
                continue
            replacement = int(code["value"], 16)
            if op == "A7": replacement &= 0xFFFF
            if op == "A8": replacement &= 0xFF
            key = (patch["serial"], patch["revision_hint"], code["address"])
            writes.setdefault(key, {}).setdefault(replacement, set()).add(
                patch["source"] + "#" + patch["name"])
    conflicts = []
    for (serial, revision, address), values in writes.items():
        if len(values) > 1:
            conflicts.append({"serial": serial, "revision_hint": revision,
                              "address": address, "values": {
                                  f"{value:X}": sorted(origins) for value, origins in values.items()}})
    return {"schema": 1, "root": str(root), "counts": counts,
            "potential_conflicts": conflicts, "patches": patches}


def write_candidate_db(catalog: dict, path: Path) -> int:
    """Compact inventory of A7-only candidates. It is never consumed by the PRX yet."""
    selected = []
    for patch in catalog["patches"]:
        codes = patch["codes"]
        if patch["serial"] and patch["activation"] == "EndFrame" and codes and all(
            c.get("word", "").startswith("A7") and c["class"] == "translate" for c in codes
        ):
            selected.append(patch)
    data = bytearray(struct.pack("<4sHH", b"PWDB", 1, len(selected)))
    for patch in selected:
        data += patch["serial"].encode("ascii").ljust(11, b"\0")
        data += bytes.fromhex(patch["revision_hint"]) if patch["revision_hint"] else bytes(8)
        data += struct.pack("<H", len(patch["codes"]))
        for code in patch["codes"]:
            packed = int(code["value"], 16)
            data += struct.pack("<IHH", code["address"], packed >> 16, packed & 0xFFFF)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)
    return len(selected)


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("root", type=Path, help="local upstream checkout or fixture directory")
    ap.add_argument("--output", type=Path, default=Path("generated/catalog.json"))
    ap.add_argument("--candidate-db", type=Path, default=None)
    ap.add_argument("--source-url", default=None, help="canonical upstream repository URL")
    ap.add_argument("--license-note", default=None, help="human-readable rights note")
    args = ap.parse_args()
    catalog = inventory(args.root)
    catalog["source_url"] = args.source_url
    catalog["license_note"] = args.license_note
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(catalog, indent=2) + "\n", encoding="utf-8")
    selected = write_candidate_db(catalog, args.candidate_db) if args.candidate_db else 0
    print(json.dumps({"patches": len(catalog["patches"]), "counts": catalog["counts"],
                      "a7_candidates": selected, "catalog": str(args.output)}))


if __name__ == "__main__":
    main()
