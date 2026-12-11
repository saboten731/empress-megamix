"""Exercise signed song aliases at the native BGA callback boundary."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


class BgaBindingTest(unittest.TestCase):
    def test_song_alias_for_native_layer_callbacks(self):
        source = Path(__file__).resolve().parents[2] / "ci" / "test_bga_binding.c"
        if not source.exists():
            self.skipTest("source checkout fixture")
        cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
        if not cc:
            self.skipTest("C compiler required")
        with tempfile.TemporaryDirectory() as temp:
            program = Path(temp) / "test-bga-binding.exe"
            subprocess.run(
                [cc, "-std=c11", "-Wall", "-Wextra", "-Werror", str(source),
                 "-o", str(program)],
                check=True,
            )
            subprocess.run([str(program)], check=True)
