"""Exercise legacy BGA seam detection and quad geometry without retail data."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


class BgaSeamsTest(unittest.TestCase):
    def test_legacy_tiles_join_on_the_native_grid(self):
        source = Path(__file__).resolve().parents[2] / "ci" / "test_bga_seams.c"
        if not source.exists():
            self.skipTest("source checkout fixture")
        cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
        if not cc:
            self.skipTest("C compiler required")
        with tempfile.TemporaryDirectory() as temp:
            program = Path(temp) / "test-bga-seams.exe"
            subprocess.run(
                [cc, "-std=c11", "-Wall", "-Wextra", "-Werror", str(source),
                 "-o", str(program)],
                check=True,
            )
            subprocess.run([str(program)], check=True)
