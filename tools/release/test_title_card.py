"""Exercise DATA1 completion with padded and compact title-card headers."""
from pathlib import Path
import platform
import subprocess
import sys
import tempfile
import unittest


class TitleCardTest(unittest.TestCase):
    @unittest.skipUnless(sys.platform == "linux" and platform.machine() == "x86_64",
                         "the freestanding fixture uses the Linux i386 syscall ABI")
    def test_card_headers_at_load_completion(self):
        source = Path(__file__).resolve().parents[2] / "ci" / "test_title_card.c"
        if not source.exists():
            self.skipTest("source checkout fixture")
        with tempfile.TemporaryDirectory() as temp:
            program = Path(temp) / "test-title-card"
            subprocess.run(["gcc", "-m32", "-Os", "-ffreestanding", "-fno-builtin",
                            "-fno-pie", "-no-pie", "-nostdlib", "-static",
                            "-ffunction-sections", "-Wl,--gc-sections", str(source),
                            "-o", str(program)], check=True)
            subprocess.run([str(program)], check=True)
