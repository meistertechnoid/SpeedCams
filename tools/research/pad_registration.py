"""Compare ID6 native pad registration and RHMI destinations, read-only."""
import argparse
import json
from pathlib import Path
import re


def inspect(path):
    native = []
    destinations = []
    plugin = None
    with path.open(encoding="utf-8", errors="replace") as log:
        for index, line in enumerate(log, 1):
            if "registerControllerForPadState" in line:
                match = re.search(r"mainStateID\(3\)\s*,\s*padStateID\((\d+)\)", line)
                if match:
                    native.append((index, int(match[1])))
            if "Loading plugin:" in line and "SpeedCam.manifest" in line and plugin is None:
                plugin = index
            match = re.search(r"New pad for state (\d+): .*<SpeedCam\.180>", line)
            if match:
                destinations.append((index, int(match[1])))
    return dict(run=path.parents[1].name, registrations=native,
                distinct_ids=sorted({state for _, state in native}),
                plugin_line=plugin, rhmi=destinations)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("logs", nargs="+", type=Path)
    reports = [inspect(path) for path in parser.parse_args().logs]
    print(json.dumps(reports, indent=2))
    if any(not r["registrations"] or not r["rhmi"] for r in reports):
        parser.error("Incomplete capture. Inspect the log before interpreting ID counts.")
