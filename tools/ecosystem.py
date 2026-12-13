"""Multi-source widescreen inventory, normalization, deduplication and audit.

Inputs are read-only. Generated personal-use data is excluded from git. This
does not confer redistribution rights on supplied archives or original codes.
"""
from __future__ import annotations
import argparse
from collections import Counter, defaultdict
import hashlib
import json
from pathlib import Path
import re
import subprocess
import code_vm
from import_patches import inventory, split_sections, WIDE

import archive_reader as arc
SERIAL = re.compile(r"\b((?:SC|SL|SI|PA|PC)[A-Z]{2})[-_ ]?(\d{3})[.]?(\d{2})\b", re.I)
CODE = re.compile(r"^([0-9a-f]{8})\s+([0-9a-f]{4,8})(?:\s*(?://|#|;).*)?$", re.I)
ASPECT = re.compile(r"(\d+)\s*[:x/\-]\s*(\d+)", re.I)
IGNORE = re.compile(r"PROJECT_CONTEXT|PROJECT_HANDOFF|ZED_THREAD_CONTEXT|^chain[.]txt$|project-inspector", re.I)


def serials(text):
    return sorted({f"{m[1].upper()}-{m[2]}{m[3]}" for m in SERIAL.finditer(text)})


def write_changed(path: Path, data: bytes):
    path.parent.mkdir(parents=True, exist_ok=True)
    if not path.exists() or path.read_bytes() != data: path.write_bytes(data)


def json_changed(path, data):
    write_changed(path, (json.dumps(data, indent=2, ensure_ascii=False) + "\n").encode())


def aspect(name, metadata=None):
    hit = ASPECT.search(name)
    if hit: return f"{hit[1]}:{hit[2]}"
    settings = (metadata or {}).get("OverrideAspectRatio", [])
    return settings[0] if len(settings) == 1 else "unspecified"


def entry(source, member, text, name, codes, ids, **extra):
    pairs, errors = [], []
    for line_number, line in codes:
        match = CODE.fullmatch(line.strip())
        if match: pairs.append(tuple(int(x, 16) for x in match.groups()))
        else: errors.append(f"line {line_number}: malformed code: {line}")
    dialect = extra.pop("dialect", "Gameshark")
    errors.extend(code_vm.validate(pairs, dialect))
    if pairs and not any(word >> 24 in code_vm.WRITES for word, _ in pairs):
        errors.append("no writable memory instructions")
    if not errors: pairs = code_vm.normalize(pairs, dialect)
    notes = [line for line in text.splitlines() if line.strip() and
             not CODE.fullmatch(line.strip()) and not set(line.strip()) <= {"-", "="}]
    return dict(source=source, member=member, name=name, serials=ids, explicit_serials=list(ids), notes=notes,
                aspect=aspect(name, extra.get("metadata")), dialect=dialect,
                codes=pairs, issues=errors, source_text=text,
                document_sha256=hashlib.sha256(text.encode()).hexdigest(), **extra)


def archive_entries(source, member, text):
    """Recognize explicit code sections only. HEX search/replace is separate."""
    if not member.lower().endswith("cheats.txt"): return []
    lines = text.splitlines()
    ids = serials(text[:2500]); result = []
    author = next((s.strip() for s in lines if re.search(r"widescreen hack by", s, re.I)), None)
    game_header = next((s.strip() for s in lines if s.strip().startswith("#") and serials(s)), "")
    active, name, body = False, "Widescreen (aspect unspecified)", []
    prefix, master = [], False
    def finish():
        if body and body != prefix:
            result.append(entry(source, member, text, name, body.copy(), ids,
                                author=author, game_header=game_header, activation="Repeated",
                revision_labels=re.findall(r"\[v[\d.]+\]", game_header, re.I),
                timing_note="Archive does not specify scheduling frequency"))
        body.clear()
    for number, raw in enumerate(lines, 1):
        line = raw.strip()
        if re.match(r"Widescreen hack by", line, re.I):
            finish(); author=line; prefix=[];master=False;continue
        if re.match(r"(?://)?\s*(?:ALTERNATIVE\s*:|Updated version|Old widescreen patch)", line, re.I):
            finish(); prefix=[];master=False;continue
        if re.search(r"Master code is replaced", line, re.I):
            prefix=[];master=False;continue
        if re.match(r"//\s*Master Code\s*$", line, re.I):
            finish(); prefix=[];master=True;continue
        if re.search(r"GAMESHARK|ACTION REPLAY CODES", line, re.I) and not line.startswith("//"):
            finish(); active = True; continue
        if re.match(r"HEXADECIMAL|HEX VALUES|SEARCH\s*:", line, re.I):
            finish(); active = False; continue
        if not active: continue
        if ((line.startswith("//") and WIDE.search(line)) or re.match(r"(?://)?\s*(?:Eyefinity|Ultra Widescreen)",line,re.I)):
            finish(); master=False; name = line.removeprefix("//").strip();body.extend(prefix);continue
        if not line or line.startswith(("//", "#", ";", "$")) or set(line) <= {"-", "="}: continue
        if CODE.match(line) or re.match(r"^[0-9a-f]{8}\b", line, re.I):
            (prefix if master else body).append((number, line))
        # Prose remains verbatim in source_text. Numeric code-shaped lines above
        # remain diagnostics if malformed; notes never become executable code.
    finish()
    return result


def duck_entries(root):
    result = []
    for p in inventory(root)["patches"]:
        text = arc.decode_text((root / p["source"]).read_bytes())
        section = next(s for s in split_sections(text) if s["name"] == p["name"])
        # Keep the complete original document and metadata, including comments.
        item = entry("duckstation", p["source"], text, p["name"], section["lines"],
                     [p["serial"]] if p["serial"] else [], metadata=p["metadata"],
                     author=p["author"], revision=p["revision_hint"], activation=p["activation"],
                     dialect=p["type"])
        item["source_sha256"] = p["source_sha256"]
        if p["activation"] not in ("EndFrame", "Manual", "Repeated"):
            item["issues"].append("unsupported activation: " + p["activation"])
        if any(k in p["metadata"] for k in ("Option", "OptionRange")):
            item["issues"].append("unresolved source option")
        renderer = {k:v for k,v in p["display_settings"].items() if k != "OverrideAspectRatio" and
                    not (k == "DisableWidescreenRendering" and v == ["True"])}
        if renderer: item["issues"].append("emulator-specific requirements: " + json.dumps(renderer))
        result.append(item)
    return result


def retro_entries(root, source="retroarch-local", allowed_files=None):
    result = []
    for path in sorted(root.glob("*.cht")):
        if allowed_files is not None and path.name not in allowed_files: continue
        raw=path.read_bytes(); digest=hashlib.sha256(raw).hexdigest()
        if allowed_files is not None and digest!=allowed_files[path.name]:
            raise ValueError("pinned source file hash mismatch: "+str(path))
        text = arc.decode_text(raw)
        if not WIDE.search(text): continue
        fields = dict(re.findall(r'^\s*(\w+)\s*=\s*"(.*)"\s*$', text, re.M))
        for key, value in fields.items():
            match = re.fullmatch(r"cheat(\d+)_desc", key)
            if not match or not WIDE.search(value): continue
            code = fields.get(f"cheat{match[1]}_code", "")
            item = entry(source, path.name, text, value,
                         list(enumerate(code.split("+"), 1)), serials(text), activation="Repeated")
            item["source_sha256"] = digest
            if not item["serials"]: item["issues"].append("no authoritative serial mapping; title name alone is insufficient")
            result.append(item)
    return result


def cookie_entries(root):
    result = []
    # Pre-generated parameter-free upstream outputs; templates remain inventoried.
    for path in sorted((root / "PS1").rglob("*")):
        if not path.is_file() or path.suffix.lower() not in (".cht", ".txt", ".ini"): continue
        text = arc.decode_text(path.read_bytes())
        if not WIDE.search(str(path.relative_to(root))) and not WIDE.search(text): continue
        sections = split_sections(text)
        for s in sections:
            if not WIDE.search(s["name"]): continue
            result.append(entry("silent", str(path.relative_to(root)).replace("\\", "/"), text,
                                s["name"], s["lines"], serials(text), activation="Repeated",
                                metadata=s["metadata"], region_revision=path.stem))
    return result


def summarize(entries, manifests):
    unique = {}; counts = Counter(); families = Counter(); combinations = Counter()
    cumulative = set(); revisions_seen=set(); additions = {}; source_keys = defaultdict(set)
    # Full ordered code body and aspect, scoped to explicit serial: no unsafe title merging.
    for item in entries:
        for w, _ in item["codes"]: families[f"{w >> 24:02X}"] += 1
        combinations[",".join(sorted({f"{w >> 24:02X}" for w, _ in item["codes"]}))] += 1
        normalized = json.dumps([item["aspect"], item["codes"]], separators=(",", ":"))
        body_id = hashlib.sha256(normalized.encode()).hexdigest()
        item["body_id"] = body_id
        for serial in item["serials"] or [None]:
            key = (serial, body_id)
            source_keys[item["source"]].add(key)
            if key not in unique:
                unique[key] = dict(serial=serial, body_id=body_id, aspect=item["aspect"],
                                   codes=item["codes"], provenance=[], issues=[], activation=item["activation"])
            patch = unique[key]
            patch["provenance"].append({k:v for k,v in item.items() if k not in ("codes", "source_text")})
            # Duplicate observations don't erase source-specific blockers.
            patch["issues"] = sorted(set(patch["issues"] + item["issues"]))
    for source, keys in source_keys.items():
        mapped_games = {s for s, _ in keys if s}
        games = {s for e in entries if e["source"] == source for s in e.get("explicit_serials", e["serials"])}
        revisions = {(s, e.get("revision") or r) for e in entries if e["source"] == source
                     for s in e["serials"] for r in (e.get("revision_labels") or [e.get("revision")])
                     if e.get("revision") or r}
        additions[source] = dict(entries=sum(e["source"] == source for e in entries),
                                unique_bodies=len(keys), serials=len(games),
                                mapped_serials=len(mapped_games),
                                additional_serials=len(games - cumulative),
                                additional_revision_hints=len(revisions-revisions_seen))
        cumulative |= games
        revisions_seen |= revisions
    patches = list(unique.values()); alternatives = defaultdict(list)
    for p in patches:
        issues = code_vm.validate(p["codes"])
        p["interpreter_supported"] = not issues and not p["issues"]
        p["guarded_candidate"] = p["interpreter_supported"] and code_vm.guarded_only(p["codes"])
        p["status"] = "host_supported" if p["interpreter_supported"] else "blocked"
        if p["serial"] and p["aspect"] == "16:9" and p["interpreter_supported"]:
            alternatives[p["serial"]].append(p["body_id"])
        counts[p["status"]] += 1
    for p in patches:
        p["alternatives"] = sorted(set(alternatives.get(p["serial"], [])) - {p["body_id"]})
        revisions = {q.get("revision") for q in p["provenance"] if q.get("revision")}
        p["revision_hashes"] = sorted(revisions)
        p["needs_revision_evidence"] = bool(p["serial"]) # Profiles override at DB compilation.
    archive_differences = []
    for i, first in enumerate(manifests):
        for second in manifests[i+1:]:
            a = {m["name"]:m["sha256"] for m in first["members"]}
            b = {m["name"]:m["sha256"] for m in second["members"]}
            archive_differences.append(dict(first=first["path"], second=second["path"],
                only_first=sorted(a.keys()-b.keys()), only_second=sorted(b.keys()-a.keys()),
                changed=sorted(k for k in a.keys() & b.keys() if a[k] != b[k])))
    return dict(schema=3, entries=entries, patches=patches, manifests=manifests,
                archive_differences=archive_differences, families=dict(families.most_common()),
                instruction_combinations=dict(combinations.most_common()), source_coverage=additions,
                counts=dict(discovered=len(entries), unique=len(patches),
                            serials=len({p["serial"] for p in patches if p["serial"]}),
                            source_revision_hints=len({(e.get("revision"),s) for e in entries for s in e["serials"] if e.get("revision")}),
                            fully_supported=sum(p["interpreter_supported"] for p in patches),
                            parsed_entries=sum(not any("malformed" in i for i in e["issues"]) for e in entries),
                            instruction_blocked_entries=sum(bool(code_vm.validate(e["codes"],e["dialect"])) for e in entries),
                            missing_serial_entries=sum(not e["serials"] for e in entries),
                            known_revision_hints=len(revisions_seen),
                            guarded_candidates=sum(p["guarded_candidate"] and p["aspect"] == "16:9" for p in patches),
                            blocked=sum(not p["interpreter_supported"] for p in patches),
                            alternative_serials=sum(len(set(v)) > 1 for v in alternatives.values())))


def resolve_program_mappings(entries):
    """Reuse only exact ordered-program serial mappings, with a visible basis.
    This contributes no independent revision evidence and no new serials.
    """
    known=defaultdict(list)
    for e in entries:
        if e["serials"] and not code_vm.validate(e["codes"],e["dialect"]):
            known[json.dumps(e["codes"])].append(e)
    for e in entries:
        if e["serials"] or code_vm.validate(e["codes"],e["dialect"]): continue
        matches=known.get(json.dumps(e["codes"]),[])
        if not matches: continue
        e["serials"]=sorted({s for m in matches for s in m["serials"]})
        e["mapping_basis"]=[dict(source=m["source"],member=m["member"],serials=m["serials"],
                                  evidence="exact ordered program; not independent revision validation") for m in matches]
        e["issues"]=[i for i in e["issues"] if not i.startswith("no authoritative serial mapping")]


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--root", type=Path, default=Path("."))
    ap.add_argument("--retroarch", type=Path, default=Path(r"C:\Program Files (x86)\Steam\steamapps\common\RetroArch\cheats\Sony - PlayStation"))
    ap.add_argument("--output", type=Path, default=Path("generated/ecosystem"))
    args = ap.parse_args(); entries = []; manifests = []
    if (args.root / ".upstream-chtdb").exists(): entries += duck_entries(args.root / ".upstream-chtdb")
    for path in sorted(args.root.iterdir()):
        if path.is_file() and path.suffix.lower() in (".rar", ".7z", ".zip") and not IGNORE.search(path.name):
            documents, manifest = arc.archive_documents(path); manifests.append(manifest)
            for d in documents:
                if d["name"].lower().endswith(".txt"):
                    items = archive_entries(path.name, d["name"], arc.decode_text(d["data"]))
                    for e in items:
                        e["source_sha256"]=d["sha256"];e["archive_sha256"]=manifest["sha256"]
                    entries += items
    if (args.root / ".upstream-cookie").exists(): entries += cookie_entries(args.root / ".upstream-cookie")
    if args.retroarch.exists(): entries += retro_entries(args.retroarch)
    libretro = args.root / "generated/sources/libretro/cht/Sony - PlayStation"
    if libretro.exists():
        manifest=json.loads((args.root/"generated/sources/libretro/manifest.json").read_text())
        allowed={Path(f["path"]).name:f["sha256"] for f in manifest["files"] if f["path"].endswith(".cht")}
        # Retained old cache files are harmless: removed upstream members are
        # never silently re-imported during an incremental update.
        items=retro_entries(libretro,"libretro-upstream",allowed)
        for e in items: e["upstream_revision"]=manifest["commit"]
        entries += items
    for source,checkout in (("duckstation",".upstream-chtdb"),("silent",".upstream-cookie")):
        root=args.root/checkout
        if (root/".git").exists():
            revision=subprocess.check_output(["git","-C",str(root),"rev-parse","HEAD"],text=True).strip()
            for e in entries:
                if e["source"]==source: e["upstream_revision"]=revision
    resolve_program_mappings(entries)
    policies = args.root / "data/sources.json"
    if policies.exists():
        info=json.loads(policies.read_text(encoding="utf-8"))
        for e in entries: e["source_policy"]=info.get(e["source"],{})
    report = summarize(entries, manifests)
    json_changed(args.output / "catalog.json", report)
    json_changed(args.output / "coverage.json", {k:v for k,v in report.items() if k not in ("entries", "patches", "manifests")})
    print(json.dumps(report["counts"])); print(json.dumps(report["source_coverage"]))


if __name__ == "__main__": main()
