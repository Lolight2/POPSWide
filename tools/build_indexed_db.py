"""Compile supported 16:9 memory programs, indexed by explicit disc serial.

The personal database is NOT a public redistribution package. Values/order stay
upstream. Authored validation profiles attach independent signatures only to an
exact program hash. Ordinary installation never requires a PC-side game scan.
"""
from __future__ import annotations
import argparse
import hashlib
import json
from pathlib import Path
import struct
import zlib
import code_vm
from ecosystem import json_changed, write_changed


def build(catalog, verified=None):
    records = []
    for p in catalog["patches"]:
        if not p["serial"] or p["aspect"] != "16:9" or not p["interpreter_supported"]: continue
        codes = [tuple(c) for c in p["codes"]]
        flags = 1 if code_vm.guarded_only(codes) else 0
        if p["activation"] == "Manual": flags |= 4
        records.append(dict(serial=p["serial"], name=p["provenance"][0]["name"],
                            body_id=p["body_id"], codes=codes, flags=flags, signatures=[],
                            provenance=p["provenance"]))
    if verified:
        if verified.get("schema") == 1:
            for profile in verified["profiles"]:
                matches=[r for r in records if r["serial"]==profile["serial"] and
                         hashlib.sha256(code_vm.encode(r["codes"])).hexdigest()==profile["program_sha256"]]
                if len(matches)!=1: raise ValueError("validation profile missing/ambiguous upstream program")
                r=matches[0]
                if not r["flags"]&1:
                    originals=profile.get("guard_originals",[])
                    expected={w["index"]:w for w in originals}
                    if len(expected)!=len(originals) or len(profile["signatures"])<2:
                        raise ValueError("direct adaptation needs unique originals and independent contexts")
                    guarded=[];used=set()
                    for i,(word,value) in enumerate(r["codes"]):
                        op=word>>24
                        if op in (0x30,0x80):
                            width=1 if op==0x30 else 2;w=expected.get(i)
                            if not w or w["address"]!=word&0xFFFFFF or w["width"]!=width or not 0<=w["expected"]<1<<(width*8):
                                raise ValueError("missing or inconsistent executable original")
                            guarded.append(((0xA8 if width==1 else 0xA7)<<24|w["address"],w["expected"]<<(width*8)|value));used.add(i)
                        else: guarded.append((word,value))
                    if used!=expected.keys() or not code_vm.guarded_only(guarded):
                        raise ValueError("adaptation cannot change instruction widths/order/control flow")
                    adapted=dict(r,codes=guarded,flags=r["flags"]|3,body_id=hashlib.sha256(code_vm.encode(guarded)).hexdigest(),
                                 original_body_id=r["body_id"],original_codes=r["codes"],
                                 adaptation="Exact executable originals wrapped as A7/A8; source values/order unchanged")
                    records.append(adapted);r=adapted
                r["flags"]|=2;r["signatures"]=profile["signatures"];r["validation_profile"]=profile
            verified=None
    if verified:
        for p in verified["patches"]:
            if p.get("experimental_overrides"): raise ValueError("retuned experimental values are excluded")
            codes=[]
            for w in p["runtime_writes"]:
                if w["width"] not in (1,2): raise ValueError("verified adaptation requires A7/A8-compatible width")
                shift = w["width"]*8
                codes.append(((0xA8 if w["width"]==1 else 0xA7)<<24 | w["address"],
                              w["expected"]<<shift | w["replacement"]))
            if not code_vm.guarded_only(codes): raise ValueError("invalid verified guard")
            # A validated record has priority only when its independent signatures
            # match. Keep all other candidates in the index for future evidence.
            body=hashlib.sha256(code_vm.encode(codes)).hexdigest()
            records.append(dict(serial=p["serial"], name=p["name"], body_id=body, codes=codes,
                                flags=(7 if p.get('manual_start') else 3)|(8 if p.get('alternative') else 0), signatures=p["signatures"], provenance=[p],
                                adaptation="Guard direct writes using owned executable originals; published values unchanged"))
    records.sort(key=lambda p:(p["serial"],p["body_id"]))
    if not 1<=len(records)<=10000: raise ValueError("index count outside limits")
    index=bytearray(); payload=bytearray(); offset=32+24*len(records)
    for p in records:
        code_vm.normalize(p["codes"])
        name=p["name"].encode("ascii",errors="replace")[:63]
        sigs=p["signatures"]
        raw=struct.pack("<IHH64s32s",p["flags"],len(p["codes"]),len(sigs),name,bytes.fromhex(p["body_id"]))
        raw+=code_vm.encode(p["codes"])
        for s in sigs: raw+=struct.pack("<III",s["address"],s["length"],s["crc32"])
        index+=struct.pack("<11sBIII",p["serial"].encode(),0,offset+len(payload),len(raw),zlib.crc32(raw))
        payload+=raw
    header=struct.pack("<4sHHIIIII",b"PWIX",3,24,len(records),32+len(index)+len(payload),
                       zlib.crc32(index),32+len(index),0)
    data=header+struct.pack("<I",zlib.crc32(header))+index+payload
    return data,records


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--catalog",type=Path,default=Path("generated/ecosystem/catalog.json"))
    ap.add_argument("--verified",type=Path,default=Path("data/validation.json"))
    ap.add_argument("--output",type=Path,default=Path("generated/ecosystem/patches.pwix"))
    a=ap.parse_args(); catalog=json.loads(a.catalog.read_text(encoding="utf-8"))
    verified=json.loads(a.verified.read_text(encoding="utf-8")) if a.verified.exists() else None
    data,records=build(catalog,verified)
    write_changed(a.output,data)
    report=dict(format="PWIX v3",sha256=hashlib.sha256(data).hexdigest(),bytes=len(data),
                records=len(records),serials=len({p["serial"] for p in records}),
                guarded_records=sum(bool(p["flags"]&1) for p in records),
                independently_validated_records=sum(bool(p["flags"]&2) for p in records),
                unguarded_records=sum(not(p["flags"]&1) for p in records),
                public_redistribution=False,patches=records)
    json_changed(a.output.with_suffix(".json"),report)
    print(json.dumps({k:v for k,v in report.items() if k!="patches"}))


if __name__=="__main__": main()
