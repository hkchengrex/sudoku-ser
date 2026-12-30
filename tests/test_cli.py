# SPDX-License-Identifier: MIT
"""Black-box tests for a built serate executable. Only the standard library is needed."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile
import unittest

BIN = "serate.exe" if os.name == "nt" else "serate"
EXE = Path(os.environ.get("SERATE_EXE", BIN if Path(BIN).is_file() else Path("build") / BIN)).resolve()
POINTING = "000010006000050790800603004080000031003008007000400000514000000000000503600001000"
HIDDEN_PAIR = "200010800000805000006400010000000008904000037010000540060008090000300004007090300"
PEARL = "000008300040070000000200701007053008900001050000900600026040500000000000108005002"


def run(*args, data="", check=True):
    return subprocess.run([EXE, *args], input=data, capture_output=True,
                          text=True, timeout=30, check=check)


class CommandTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not EXE.is_file() and __name__ != "__main__" and "SERATE_EXE" not in os.environ:
            raise unittest.SkipTest("Build the serate command before running these tests")

    def test_information(self):
        self.assertEqual(run("--version").stdout, "1.2.1.3\n")
        self.assertEqual(run("-V").stdout, "1.2.1.3\n")
        self.assertIn("--pearl", run("--man").stderr)
        self.assertIn("<html", run("-h").stderr)

    def test_filters(self):
        self.assertEqual(run(POINTING, HIDDEN_PAIR, PEARL).stdout,
                         "9.7/1.2/1.2\n9.4/1.2/1.2\n8.4/8.4/2.6\n")
        self.assertEqual(run("-p", POINTING, PEARL).stdout, "20.0/1.2/1.2\n8.4/8.4/2.6\n")
        self.assertEqual(run("--diamond", POINTING, PEARL).stdout, "20.0/1.2/1.2\n20.0/0.0/2.6\n")

    def test_stdin(self):
        dotted = POINTING.replace("0", ".")
        suffix = " label " + "x" * 8192
        data = f"short\n\n{dotted}{suffix}\n{HIDDEN_PAIR}"
        self.assertEqual(run(data=data).stdout, "9.7/1.2/1.2\n9.4/1.2/1.2\n")
        self.assertEqual(run("--input=-", "--format=%n %g %r %% %q %", data=data).stdout,
                         f"1 {dotted}{suffix} 9.7 % % %\n2 {HIDDEN_PAIR} 9.4 % % %\n")
        self.assertRegex(run("-f%e", POINTING).stdout, r"^\d+\.\d\ds\n$")

    def test_files(self):
        with tempfile.TemporaryDirectory() as folder:
            src, dst = Path(folder) / "puzzles.txt", Path(folder) / "ratings.txt"
            src.write_text(POINTING + "\n" + HIDDEN_PAIR, encoding="ascii")
            result = run(f"--in={src}", "-o", dst, "-f", "%r,%p,%d")
            self.assertEqual(result.stdout, "")
            self.assertEqual(dst.read_text(encoding="ascii"), "9.7,1.2,1.2\n9.4,1.2,1.2\n")
            self.assertNotEqual(run("-i", src, "--output", src, check=False).returncode, 0)
            self.assertTrue(src.read_text(encoding="ascii").startswith(POINTING))

    def test_file_alias(self):
        with tempfile.TemporaryDirectory() as folder:
            src, alias = Path(folder) / "input.txt", Path(folder) / "alias.txt"
            src.write_text(POINTING, encoding="ascii")
            try:
                os.link(src, alias)
            except OSError:
                # Sandboxed environments may forbid hard links.
                alias = os.path.join(folder, ".", src.name)
            self.assertNotEqual(run("-i", src, "-o", alias, check=False).returncode, 0)
            with src.open("rb") as data:
                process = subprocess.run([EXE, "-o", alias], stdin=data, capture_output=True, timeout=30)
            self.assertNotEqual(process.returncode, 0)
            self.assertEqual(src.read_text(encoding="ascii"), POINTING)

    def test_bad_input(self):
        self.assertNotEqual(run("--unknown", check=False).returncode, 0)
        self.assertNotEqual(run("-f", check=False).returncode, 0)
        self.assertEqual(run("0"*81).stdout, "20.0/0.0/0.0\n")
        result = run("1"*81, POINTING, check=False)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("invalid", result.stderr)
        self.assertEqual(result.stdout, "0.0/0.0/0.0\n9.7/1.2/1.2\n")


if __name__ == "__main__":
    if len(sys.argv) > 1 and not sys.argv[1].startswith("-"):
        EXE = Path(sys.argv.pop(1)).resolve()
    unittest.main()
