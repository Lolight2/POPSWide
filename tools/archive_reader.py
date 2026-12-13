"""Bounded, read-only archive ingestion. Never extracts paths or executes content."""
from __future__ import annotations
import hashlib
import re
import shutil
import subprocess
import threading
import zlib
from pathlib import Path, PurePosixPath

MAX_MEMBER = 4 * 1024 * 1024
MAX_TOTAL = 64 * 1024 * 1024
MAX_FILES = 10000


def bounded_run(args, limit, timeout=60):
    process = subprocess.Popen(args, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
    timer = threading.Timer(timeout, process.kill)
    timer.start()
    try:
        raw = process.stdout.read(limit + 1)
        if len(raw) > limit:
            raise ValueError("archive subprocess output exceeds declared budget")
        process.wait(timeout=5)
        if process.returncode:
            raise ValueError(f"archive subprocess failed/timed out (exit {process.returncode})")
        return raw
    finally:
        timer.cancel()
        if process.poll() is None:
            process.kill(); process.wait()
        process.stdout.close()


def safe_name(name: str) -> str:
    name = name.replace("\\", "/")
    path = PurePosixPath(name)
    if not name or path.is_absolute() or ":" in name or "\0" in name or ".." in path.parts:
        raise ValueError("unsafe archive member path: " + repr(name))
    if any(part.endswith((".", " ")) for part in path.parts):
        raise ValueError("ambiguous Windows archive member: " + repr(name))
    return str(path)


def archive_documents(path: Path) -> tuple[list[dict], dict]:
    executable = shutil.which("7z") or shutil.which("7z.exe")
    if not executable:
        raise ValueError("7-Zip is required for bounded RAR ingestion")
    if path.stat().st_size > MAX_TOTAL:
        raise ValueError("archive exceeds compressed input budget")
    listing = bounded_run([executable, "l", "-slt", "-sccUTF-8", str(path)],
                          4*1024*1024, 30).decode("utf-8-sig")
    body = listing.split("----------", 1)
    if len(body) != 2:
        raise ValueError("unrecognized archive listing")
    entries, seen, total = [], set(), 0
    for block in re.split(r"\r?\n\s*\r?\n", body[1].strip()):
        fields = dict(line.split(" = ", 1) for line in block.splitlines() if " = " in line)
        if not fields.get("Path"):
            continue
        name = safe_name(fields["Path"])
        if any(fields.get(k) for k in ("Symbolic Link", "Hard Link", "Copy Link")) or fields.get("Encrypted") == "+":
            raise ValueError("linked/encrypted member is not accepted")
        if fields.get("Alternate Stream") == "+":
            raise ValueError("alternate stream is not accepted")
        if fields.get("Folder") == "+" or fields.get("Attributes", "").startswith("D"):
            continue
        length = int(fields.get("Size", "-1"))
        if name.casefold() in seen or not 0 <= length <= MAX_MEMBER:
            raise ValueError("duplicate or oversized archive member")
        seen.add(name.casefold()); total += length
        entries.append(dict(name=name, size=length, crc32=fields.get("CRC")))
        if len(entries) > MAX_FILES or total > MAX_TOTAL:
            raise ValueError("archive exceeds ingestion budget")
    # 7-Zip streams members in archive order. CRC and total-length checks make
    # that ordering a checked condition rather than an assumption.
    raw = bounded_run([executable, "x", "-so", "-y", "-spd", str(path)],total)
    if len(raw) != total:
        raise ValueError("archive output differs from declared bounded size")
    documents, at = [], 0
    for entry in entries:
        data = raw[at:at + entry["size"]]; at += entry["size"]
        if entry["crc32"] and zlib.crc32(data) != int(entry["crc32"], 16):
            raise ValueError("archive order/integrity check failed for " + entry["name"])
        entry["sha256"] = hashlib.sha256(data).hexdigest()
        documents.append(dict(entry, data=data))
    manifest = dict(path=str(path), sha256=hashlib.sha256(path.read_bytes()).hexdigest(),
                    files=len(entries), uncompressed_bytes=total, members=entries)
    return documents, manifest


def decode_text(data: bytes) -> str:
    if b"\0" in data[:256]:
        if data.startswith((b"\xff\xfe", b"\xfe\xff")):
            return data.decode("utf-16")
        raise ValueError("binary member")
    try:
        return data.decode("utf-8-sig")
    except UnicodeDecodeError:
        return data.decode("cp1252")
