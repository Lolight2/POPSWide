import sys
import tempfile
import unittest
from pathlib import Path
import struct
import zlib

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import archive_reader
import code_vm
import ecosystem
import build_indexed_db


class EcosystemTests(unittest.TestCase):
    def test_archive_paths(self):
        for name in ("../x", "C:/x", "/x", "foo/../x", "x/evil.", "x/a ", "x:a"):
            with self.subTest(name=name), self.assertRaises(ValueError): archive_reader.safe_name(name)
        self.assertEqual(archive_reader.safe_name("a\\b.txt"), "a/b.txt")

    def test_archive_sections_not_hex_or_commented_variants(self):
        text = ("Widescreen hack by Original Author\n#Test (SCPS_100.31)\n"
                "GAMESHARK/ACTION REPLAY CODES\n//Widescreen 16:9\n"
                "D0010000 1234\n80010000 5678 // kept note\n"
                "//Eyefinity\n//80010000 0000\nHEXADECIMAL VALUES\n"
                "Search:\n12345678 12345678\n")
        p = ecosystem.archive_entries("local", "Test/CHEATS.TXT", text)
        self.assertEqual(len(p), 1)
        self.assertEqual(p[0]["serials"], ["SCPS-10031"])
        self.assertEqual(p[0]["codes"], [(0xD0010000, 0x1234), (0x80010000, 0x5678)])
        self.assertIn("kept note", p[0]["source_text"])
        self.assertEqual(p[0]["author"], "Widescreen hack by Original Author")

    def test_dialects_and_order(self):
        pair = [(0x90001000, 0x1234)]
        self.assertEqual(code_vm.normalize(pair), pair)
        # CWCheat POPS 90 is a condition, never a 32-bit write.
        self.assertTrue(code_vm.validate(pair, "CWCheat"))  # dangling
        self.assertEqual(code_vm.normalize(pair + [(0x80002000, 7)], "CWCheat")[0][0], 0xD1001000)
        for pairs in ([(0xF4001000, 1)], [(0x801FFFFF, 1)], [(0x80200000, 1)],
                      [(0x80001000, 0x10000)], [(0xA8001000, 0x10000)]):
            self.assertTrue(code_vm.validate(pairs))
        self.assertFalse(code_vm.validate([(0xA7001000, 0x12345678)]))

    def test_archive_master_dependency_survives_variant_heading(self):
        text = ("#Game (SLUS-12345)\nGAMESHARK CODES\n//Master Code\nC0001000 0005\n"
                "//Widescreen 16:9\n80002000 1234\n//Eyefinity\n//80002000 5678\n")
        p=ecosystem.archive_entries("a","CHEATS.TXT",text)
        self.assertEqual(len(p),1)
        self.assertEqual(p[0]["codes"],[(0xC0001000,5),(0x80002000,0x1234)])

    def test_full_source_dedup_preserves_provenance_and_alternatives(self):
        text = "A7001000 10000E00"
        def make(source, value):
            return ecosystem.entry(source, "game", text, "Widescreen 16-9",
                [(1, f"A7001000 {value:08X}")], ["SLUS-12345"], activation="EndFrame")
        report = ecosystem.summarize([make("a",0x10000E00),make("b",0x10000E00),make("c",0x10000C00)],[])
        self.assertEqual(report["counts"]["unique"],2)
        self.assertEqual(len(report["patches"][0]["provenance"]),2)
        self.assertEqual(len(report["patches"][0]["alternatives"]),1)
        self.assertEqual(report["source_coverage"]["b"]["additional_serials"],0)

    def test_index_crc_and_no_unverified_flag_promotion(self):
        p = ecosystem.entry("a", "game", "", "16:9", [(1,"A7001000 10000E00")],
                            ["SLUS-12345"],activation="EndFrame")
        report = ecosystem.summarize([p], [])
        binary, records = build_indexed_db.build(report)
        self.assertEqual(binary[:4], b"PWIX")
        self.assertEqual(zlib.crc32(binary[:28]),struct.unpack_from("<I",binary,28)[0])
        self.assertEqual(zlib.crc32(binary[32:56]),struct.unpack_from("<I",binary,16)[0])
        self.assertEqual(records[0]["flags"],1)

    def test_noop_update_does_not_rewrite(self):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/"output";ecosystem.write_changed(p,b"data"); stamp=p.stat().st_mtime_ns
            ecosystem.write_changed(p,b"data");self.assertEqual(p.stat().st_mtime_ns,stamp)

    def test_incremental_cache_uses_manifest_not_stale_files(self):
        import hashlib
        with tempfile.TemporaryDirectory() as d:
            root=Path(d)
            raw=b'cheat0_desc = "Widescreen 16:9"\ncheat0_code = "80001000 1234"\n'
            (root/"current.cht").write_bytes(raw);(root/"removed-upstream.cht").write_bytes(raw)
            allowed={"current.cht":hashlib.sha256(raw).hexdigest()}
            self.assertEqual(len(ecosystem.retro_entries(root,"libretro-upstream",allowed)),1)
            (root/"current.cht").write_bytes(raw+b"changed")
            with self.assertRaises(ValueError): ecosystem.retro_entries(root,"libretro-upstream",allowed)


if __name__ == "__main__": unittest.main()
