import sys
from pathlib import Path
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tools"))
from prepare_xita import profile_from_manifest, ENTRY, TITLE

class ProfileTests(unittest.TestCase):
    def manifest(self):
        return {"certificate":{"title_id":TITLE},"base_address":0x10000,
                "size_of_image":0x400000,"entry_point":ENTRY,
                "sections":[{"virtual_address":0x10000,"virtual_size":0x300000}]}
    def test_discovery_no_halo_hooks(self):
        p=profile_from_manifest(self.manifest(),"a"*64)
        self.assertEqual(p["id"],"scarface_5849")
        self.assertEqual(p["function_overrides"],{})
        self.assertEqual(p["roots"],[])
        self.assertNotIn("adapter",p)
    def test_wrong_title(self):
        m=self.manifest()
        m["certificate"]["title_id"]=0x4D530064
        with self.assertRaises(ValueError):
            profile_from_manifest(m,"a"*64)
    def test_wrong_entry(self):
        m=self.manifest()
        m["entry_point"]+=1
        with self.assertRaises(ValueError):
            profile_from_manifest(m,"a"*64)
    def test_missing_section(self):
        m=self.manifest()
        m["sections"]=[]
        with self.assertRaises(ValueError):
            profile_from_manifest(m,"a"*64)
