import json
import subprocess
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
TOOL = ROOT / "tools" / "caspian-app.py"


def run_tool(*args, succeeds=True):
    result = subprocess.run(
        [sys.executable, str(TOOL), *map(str, args)],
        capture_output=True,
        text=True,
    )
    if succeeds:
        if result.returncode:
            raise AssertionError(result.stderr)
    elif result.returncode == 0:
        raise AssertionError("command unexpectedly succeeded")
    return result


class CaspianAppBundleTest(unittest.TestCase):
    def create_project(self, root, sources=None):
        root.mkdir(parents=True)
        manifest = {
            "format": "CAPP/1",
            "id": "sample-app",
            "version": "1.0.0",
            "title": "Sample App",
            "abi": 1,
            "sources": sources or ["main.cpp", "include/api.hpp"],
        }
        (root / "caspian-app.json").write_text(json.dumps(manifest), encoding="utf-8")
        (root / "main.cpp").write_text("extern \"C\" int app(void) { return 1; }\n", encoding="utf-8")
        include = root / "include"
        include.mkdir()
        (include / "api.hpp").write_text("#pragma once\n", encoding="utf-8")
        return manifest

    def test_pack_inspect_unpack_round_trip_is_deterministic(self):
        with tempfile.TemporaryDirectory() as temp:
            temp = Path(temp)
            project = temp / "project"
            self.create_project(project)
            first = temp / "first.capp"
            second = temp / "second.capp"
            run_tool("validate", project)
            run_tool("pack", project, first)
            run_tool("pack", project, second)
            self.assertEqual(first.read_bytes(), second.read_bytes())
            result = run_tool("inspect", first)
            self.assertIn("id: sample-app", result.stdout)
            self.assertIn("source-only", result.stdout)
            run_tool("unpack", first, temp / "out")
            self.assertEqual(
                (temp / "out" / "sample-app" / "main.cpp").read_text(encoding="utf-8"),
                (project / "main.cpp").read_text(encoding="utf-8"),
            )

    def test_rejects_traversal_and_manifest_as_source(self):
        with tempfile.TemporaryDirectory() as temp:
            temp = Path(temp)
            project = temp / "project"
            self.create_project(project, ["../escape.c"])
            result = run_tool("validate", project, succeeds=False)
            self.assertIn("unsafe source path", result.stderr)
            manifest = json.loads((project / "caspian-app.json").read_text(encoding="utf-8"))
            manifest["sources"] = ["caspian-app.json"]
            (project / "caspian-app.json").write_text(json.dumps(manifest), encoding="utf-8")
            result = run_tool("validate", project, succeeds=False)
            self.assertIn("cannot be listed as source", result.stderr)

    def test_rejects_zip_slip_and_unlisted_payload(self):
        with tempfile.TemporaryDirectory() as temp:
            temp = Path(temp)
            project = temp / "project"
            manifest = self.create_project(project, ["main.cpp"])
            bundle = temp / "bad.capp"
            with zipfile.ZipFile(bundle, "w") as archive:
                archive.writestr("caspian-app.json", json.dumps(manifest))
                archive.writestr("main.cpp", "int main() { return 0; }")
                archive.writestr("../escape.c", "not safe")
            result = run_tool("inspect", bundle, succeeds=False)
            self.assertIn("unsafe source path", result.stderr)

            with zipfile.ZipFile(bundle, "w") as archive:
                archive.writestr("caspian-app.json", json.dumps(manifest))
                archive.writestr("main.cpp", "int main() { return 0; }")
                archive.writestr("payload.elf", b"\x7fELF")
            result = run_tool("inspect", bundle, succeeds=False)
            self.assertIn("unsupported source file type", result.stderr)


if __name__ == "__main__":
    unittest.main()
