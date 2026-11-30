"""Report source files over the advisory or hard line limit."""

import sys
from pathlib import Path

WARNING_LIMIT = 400
ERROR_LIMIT = 1000


def main() -> int:
    failed = False
    for path in map(Path, sys.argv[1:]):
        with path.open("rb") as source:
            lines = sum(1 for _ in source)
        if lines > ERROR_LIMIT:
            print(f"{path}:{ERROR_LIMIT + 1}: error: {lines} lines (limit {ERROR_LIMIT})")
            failed = True
        elif lines > WARNING_LIMIT:
            print(f"{path}:{WARNING_LIMIT + 1}: warning: {lines} lines (limit {WARNING_LIMIT})")
    return int(failed)


if __name__ == "__main__":
    sys.exit(main())
