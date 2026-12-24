#!/usr/bin/env python3
import os
import posixpath
import re
import sys

from check_protocol_boundary import angle_violations, walk_sources

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DISCIPLINES = os.path.join(ROOT, "firmware", "disciplines")
QUOTED = re.compile(r'^\s*#\s*include\s*"([^"]+)"', re.M)

READABLE = ("core/model/", "core/flight/", "core/traffic/", "core/units/", "core/util/",
            "protocols/common/")


def violations(disciplines=DISCIPLINES):
    found = []
    for relative, text in walk_sources(disciplines):
        readable = READABLE + (posixpath.dirname(relative) + "/",)
        found += angle_violations(relative, text)
        found += [f'{relative} includes "{header}", which a discipline may not read'
                  for header in QUOTED.findall(text)
                  if not posixpath.normpath(header).startswith(readable)]
    return found


def main():
    found = violations()
    for violation in found:
        print(violation, file=sys.stderr)
    if found:
        print(f"FAIL: {len(found)} includes reach past what a discipline reads",
              file=sys.stderr)
        return 1
    print("OK: every include under firmware/disciplines/ is one a discipline may read.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
