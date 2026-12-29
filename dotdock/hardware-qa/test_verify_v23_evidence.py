import json
import unittest
from pathlib import Path
from tempfile import TemporaryDirectory
from verify_v23_evidence import verify, check_partitions, check_receipts, ROOT, APP_BYTES

class Integrity(unittest.TestCase):
    def setUp(self):
        self.table = (ROOT/"boards/lcdwiki_es3c35p/partitions.csv").read_text().splitlines()
        receipts = ROOT/"docs/validation-v23"
        self.dash = json.loads((receipts/"dashboard-regression.json").read_text())
        self.line = json.loads((receipts/"line-chart-extended-2000.json").read_text())

    def test_actual(self):
        result = verify()
        self.assertEqual(result["free_bytes"], 585488)
        self.assertFalse(result["target_app_bytes_rechecked"])
        self.assertFalse(result["physical_release_ready"])

    def test_overlap(self):
        with self.assertRaisesRegex(ValueError, "overlapping"):
            check_partitions([r.replace("0xA40000", "0xA30000") for r in self.table], APP_BYTES)

    def test_flash_end(self):
        with self.assertRaisesRegex(ValueError, "outside"):
            check_partitions([r.replace("0x2D0000", "0x2E0000") for r in self.table], APP_BYTES)

    def test_margin(self):
        with self.assertRaisesRegex(ValueError, "headroom"):
            check_partitions(self.table, 4_500_000)

    def test_soak_growth(self):
        self.line["wasmLinearMemoryBytes"]["peak"] += 65536
        with self.assertRaisesRegex(ValueError, "line soak"):
            check_receipts(self.dash, self.line)

    def test_wrong_app(self):
        with TemporaryDirectory() as tmp:
            app = Path(tmp)/"app.bin"
            app.write_bytes(b"not firmware")
            with self.assertRaisesRegex(ValueError, "does not match"):
                verify(app=app)
