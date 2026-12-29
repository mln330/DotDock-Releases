import copy
import hashlib
import unittest
from verify_bench_image import verify

def sha(data):
    return hashlib.sha256(data).hexdigest()

class BenchImage(unittest.TestCase):
    def setUp(self):
        self.data=b"AB\xff\xffCD\xff\xff"
        self.regions={"boot":(0,4),"app":(4,8)}
        self.manifest={"flash_bytes":8,"image_sha256":sha(self.data),"regions":[
            {"name":"boot","offset":0,"size":2,"sha256":sha(b"AB")},
            {"name":"app","offset":4,"size":2,"sha256":sha(b"CD")} ]}

    def run_check(self,data,manifest=None):
        return verify(data,manifest or self.manifest,self.regions,8)

    def test_valid(self):
        self.assertTrue(self.run_check(self.data)["all_unused_bytes_erased"])
        self.assertFalse(self.run_check(self.data)["physical_release_ready"])

    def test_wrong_size(self):
        with self.assertRaisesRegex(ValueError,"wrong image size"):
            self.run_check(self.data[:-1])

    def test_unexpected_partition(self):
        m=copy.deepcopy(self.manifest)
        m["regions"][1]["name"]="new"
        with self.assertRaisesRegex(ValueError,"wrong region inventory"):
            self.run_check(self.data,m)

    def test_bad_offset(self):
        m=copy.deepcopy(self.manifest)
        m["regions"][1]["offset"]=3
        with self.assertRaisesRegex(ValueError,"bad region range"):
            self.run_check(self.data,m)

    def test_corrupt_region(self):
        with self.assertRaisesRegex(ValueError,"region digest mismatch"):
            self.run_check(b"AC"+self.data[2:])

    def test_dirty_gap(self):
        with self.assertRaisesRegex(ValueError,"non-erased gap"):
            self.run_check(b"ABx"+self.data[3:])

    def test_dirty_tail(self):
        with self.assertRaisesRegex(ValueError,"non-erased tail"):
            self.run_check(self.data[:-1]+b"x")

    def test_wrong_whole_digest(self):
        m=copy.deepcopy(self.manifest);m["image_sha256"]="0"*64
        with self.assertRaisesRegex(ValueError,"whole image digest mismatch"):
            self.run_check(self.data,m)
