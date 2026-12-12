"""Link the runtime's actual alias, collection and A/B transaction paths."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


class PersonalGraphTest(unittest.TestCase):
    def test_personal_graph(self):
        root = Path(__file__).resolve().parents[2]
        fixture = root / "ci/test_personal_graph.c"
        if not fixture.exists():
            self.skipTest("source checkout fixture")
        cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
        if not cc:
            self.skipTest("C compiler required")
        src = root / "tools/offdisc"

        def part(name, start, stop):
            text = (src / name).read_text(encoding="utf-8")
            a = text.index(start)
            return text[a:text.index(stop, a)]

        # The monolithic EE translation unit also contains fixed-address
        # peripherals. Compile the production sections before those adapters.
        parts = [
            part("songdb.c", "static const u8 UNPLAYED", "/* the pool"),
            part("songdb.c", "static u8 *save_of(", "static void window_reset"),
            part("save_runtime.c", '#include "save_checkpoint.h"', "#ifndef SAVE_HOST_TEST"),
            part("save_runtime.c", "static void ps_copy(", "/* The matching native prefix"),
            part("save_runtime.c", "static u8 *ps_primary_record(", "#ifdef INPUT_LOG"),
            part("save_compact.c", '#include "profile_mc.h"', "#ifdef SAVE_PROFILE"),
            part("song_resources.c", "static u8 *resource_record", "#ifndef SONG_RESOURCE_TEST"),
        ]
        with tempfile.TemporaryDirectory() as temp:
            exe = Path(temp) / "personal.exe"
            (Path(temp) / "runtime.inc").write_text("\n".join(parts), encoding="utf-8")
            objects = [src / (name + ".c") for name in (
                "profile_format", "profile_schema", "profile_async",
                "profile_transaction", "save_checkpoint")]
            subprocess.run([cc, "-std=c11", "-O2", "-DCP_HOST_TEST",
                            "-I", str(src), "-I", temp, str(fixture),
                            *map(str, objects), "-o", str(exe)], check=True)
            result = subprocess.run([str(exe)], check=True, stdout=subprocess.PIPE)
            self.assertIn(b"missing personal sample after two lower scores OK", result.stdout)
