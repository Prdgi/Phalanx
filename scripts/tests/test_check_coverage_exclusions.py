"""Behaviour of check_coverage_exclusions.py, driven through its command line."""

import pathlib
import subprocess
import sys
import tempfile
import unittest

SCRIPT = pathlib.Path(__file__).resolve().parent.parent / "check_coverage_exclusions.py"


def run_check(source: str) -> subprocess.CompletedProcess:
    with tempfile.TemporaryDirectory() as folder:
        path = pathlib.Path(folder) / "example.cpp"
        path.write_text(source, encoding="utf-8")
        return subprocess.run(
            [sys.executable, str(SCRIPT), str(path)],
            capture_output=True,
            text=True,
            check=False,
        )


class CoverageExclusionCheck(unittest.TestCase):
    def test_refuses_a_marker_without_a_reason(self):
        result = run_check("int a;\nint f() { return 1; } // GCOVR_EXCL_LINE\n")

        self.assertEqual(result.returncode, 1)
        self.assertIn("example.cpp:2", result.stdout)

    def test_accepts_a_marker_with_a_reason(self):
        result = run_check("int f() { return 1; } // GCOVR_EXCL_LINE: needs real hardware\n")

        self.assertEqual(result.returncode, 0, result.stdout)

    def test_accepts_a_block_whose_start_gives_the_reason(self):
        result = run_check(
            "// GCOVR_EXCL_START: platform fallback, never built on CI\n"
            "int f() { return 1; }\n"
            "// GCOVR_EXCL_STOP\n"
        )

        self.assertEqual(result.returncode, 0, result.stdout)


if __name__ == "__main__":
    unittest.main()
