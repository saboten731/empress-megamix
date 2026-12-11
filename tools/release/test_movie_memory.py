"""Exercise the PLAY allocation hooks with 32-bit pointers and synthetic heap limits."""
from pathlib import Path
import platform
import subprocess
import sys
import tempfile
import unittest


class MovieMemoryTest(unittest.TestCase):
    @unittest.skipUnless(sys.platform == "linux" and platform.machine() == "x86_64",
                         "the freestanding fixture uses the Linux i386 syscall ABI")
    def test_movie_ownership(self):
        source = Path(__file__).resolve().parents[2] / "ci" / "test_movie_memory.c"
        if not source.exists():
            self.skipTest("source checkout fixture")
        with tempfile.TemporaryDirectory() as temp:
            program = Path(temp) / "test-movie-memory"
            subprocess.run(["gcc", "-m32", "-Os", "-ffreestanding", "-fno-builtin",
                            "-fno-pie", "-no-pie", "-nostdlib", "-static",
                            "-ffunction-sections", "-Wl,--gc-sections", str(source),
                            "-o", str(program)], check=True)
            subprocess.run([str(program)], check=True)
