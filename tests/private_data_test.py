"""Run the optional permissions upgrade against made-up data only."""

import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

TOOL = Path(__file__).resolve().parents[1] / "tools/private-data.py"


class Upgrade(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.base = Path(self.tmp.name)
        self.data = self.base / "nepsis"

    def audit(self, *options, status=0):
        result = subprocess.run([sys.executable, TOOL, *options], capture_output=True,
                                env={"XDG_DATA_HOME": str(self.base)}, text=True)
        self.assertEqual(result.returncode, status, result.stderr)
        return result.stdout

    def test_repair(self):
        self.audit()
        self.assertFalse(self.data.exists())
        backup = self.data / "backups/2026-12-01_09-00-00/entries"
        backup.mkdir(parents=True)
        self.data.chmod(0o755)
        note = self.data / "confession-prep.md"
        note.write_text("A test note")
        note.chmod(0o444)
        day = backup / "2026-12-01.md"
        day.write_text("A test day")
        day.chmod(0o644)
        other = self.data / "other.md"
        other.touch(mode=0o600)
        other.chmod(0o644)
        self.audit()
        self.assertEqual(note.stat().st_mode & 0o777, 0o444)
        self.assertEqual(self.data.stat().st_mode & 0o777, 0o755)
        self.audit("--apply")
        self.assertIn("Would restrict 0 items", self.audit())
        for path in (self.data, backup, backup.parent, backup.parent.parent):
            self.assertEqual(path.stat().st_mode & 0o777, 0o700)
        self.assertEqual(note.stat().st_mode & 0o777, 0o400)
        self.assertEqual(note.read_text(), "A test note")
        self.assertEqual(day.stat().st_mode & 0o777, 0o600)
        self.assertEqual(day.read_text(), "A test day")
        self.assertEqual(other.stat().st_mode & 0o777, 0o644)

    def test_links_are_skipped(self):
        outside = self.base / "outside"
        outside.mkdir()
        day = outside / "2026-12-01.md"
        day.write_text("Unrelated")
        day.chmod(0o644)
        self.data.symlink_to(outside)
        self.audit("--apply", status=1)
        self.data.unlink()
        self.data.mkdir()
        (self.data / "entries").symlink_to(outside)
        (self.data / "nepsis.json").symlink_to(day)
        os.link(day, self.data / "intercessions.md")
        self.assertIn("Skipped 3", self.audit("--apply", status=1))
        self.assertEqual(day.stat().st_mode & 0o777, 0o644)


if __name__ == "__main__":
    unittest.main()
