#!/usr/bin/env python3

import subprocess
import sys


def main() -> int:
    if len(sys.argv) < 5:
        print(
            "usage: run_filecheck.py LOOM_OPT FILECHECK INPUT [--expect-failure] PASS...",
            file=sys.stderr,
        )
        return 2

    loom_opt, filecheck, source, *options = sys.argv[1:]
    expect_failure = "--expect-failure" in options
    options = [option for option in options if option != "--expect-failure"]

    result = subprocess.run(
        [loom_opt, source, *options],
        capture_output=True,
        text=True,
        check=False,
    )
    if expect_failure:
        if result.returncode == 0:
            print("loom-opt unexpectedly succeeded", file=sys.stderr)
            print(result.stdout, file=sys.stderr)
            return 1
        check_input = result.stderr
    else:
        if result.returncode != 0:
            print(result.stderr, file=sys.stderr)
            return result.returncode
        check_input = result.stdout

    checked = subprocess.run(
        [filecheck, source],
        input=check_input,
        text=True,
        check=False,
    )
    return checked.returncode


if __name__ == "__main__":
    raise SystemExit(main())

