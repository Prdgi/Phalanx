"""Fails when a coverage exclusion marker gives no reason.

gcovr honours markers such as GCOVR_EXCL_LINE without any explanation, so
this check holds them to the rule in CONTRIBUTING.md: every marker that starts
an exclusion is followed by a colon and the reason, as in
    // GCOVR_EXCL_LINE: unreachable, the enum is exhaustive

Usage: check_coverage_exclusions.py <file>...
"""

import re
import sys

# A _STOP marker only closes a block; the _START that opened it gives the reason.
MARKER = re.compile(r"\b[GL]COVR?_EXCL_(?!(?:BR_)?STOP\b)[A-Z_]+\b(?P<rest>.*)")
REASON = re.compile(r"\s*:\s*\S")


def unexplained_markers(path):
    with open(path, encoding="utf-8") as source:
        for number, line in enumerate(source, start=1):
            marker = MARKER.search(line)
            if marker and not REASON.match(marker.group("rest")):
                yield number


def main(paths):
    failures = [f"{path}:{number}" for path in paths for number in unexplained_markers(path)]
    for failure in failures:
        print(f"{failure}: coverage exclusion marker has no reason")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
