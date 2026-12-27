import subprocess
import sys
import tempfile
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
TOOL = ROOT / "tools" / "cpk.py"


class CpkToolTest(unittest.TestCase):
    def test_binary_payload_round_trip_and_info(self):
        with tempfile.TemporaryDirectory() as directory:
            directory = Path(directory)
            payload = directory / "payload.bin"
            package = directory / "binary.cpk"
            original = bytes((0, 1, 10, 13, 127, 255))
            payload.write_bytes(original)
            subprocess.run(
                [sys.executable, str(TOOL), "create", "binary", "1.0.1",
                 "binary sample", str(payload), str(package)],
                check=True, capture_output=True, text=True,
            )
            raw = package.read_bytes()
            header, content = raw.split(b"\n\n", 1)
            self.assertIn(b"payload-size=6", header)
            self.assertEqual(content, original)
            info = subprocess.run(
                [sys.executable, str(TOOL), "info", str(package)],
                check=True, capture_output=True, text=True,
            )
            self.assertIn("name: binary", info.stdout)
            self.assertIn("payload-size: 6", info.stdout)

    def test_refuses_empty_payload_and_overwrite(self):
        with tempfile.TemporaryDirectory() as directory:
            directory = Path(directory)
            payload = directory / "empty.bin"
            output = directory / "empty.cpk"
            payload.write_bytes(b"")
            failed = subprocess.run(
                [sys.executable, str(TOOL), "create", "empty", "1", "test",
                 str(payload), str(output)],
                capture_output=True, text=True,
            )
            self.assertNotEqual(failed.returncode, 0)
            payload.write_bytes(b"x")
            subprocess.run(
                [sys.executable, str(TOOL), "create", "empty", "1", "test",
                 str(payload), str(output)],
                check=True, capture_output=True, text=True,
            )
            failed = subprocess.run(
                [sys.executable, str(TOOL), "create", "empty", "1", "test",
                 str(payload), str(output)],
                capture_output=True, text=True,
            )
            self.assertNotEqual(failed.returncode, 0)


if __name__ == "__main__":
    unittest.main()
