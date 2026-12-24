#!/usr/bin/env python3
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PROTOCOLS = os.path.join(ROOT, "firmware", "protocols")
ANGLE = re.compile(r"^\s*#\s*include\s*<([^>]+)>", re.M)

STANDARD = {
    "algorithm", "any", "array", "atomic", "bit", "bitset", "cassert", "cctype", "cerrno",
    "cfloat", "charconv", "chrono", "cinttypes", "climits", "cmath", "compare", "complex",
    "concepts", "cstdarg", "cstddef", "cstdint", "cstdio", "cstdlib", "cstring", "ctime",
    "cwchar", "deque", "functional", "initializer_list", "iomanip", "ios", "iosfwd", "iostream",
    "istream", "iterator", "limits", "list", "map", "memory", "new", "numeric", "optional",
    "ostream", "queue", "random", "ratio", "set", "sstream", "stack", "string", "string_view",
    "tuple", "type_traits", "unordered_map", "unordered_set", "utility", "variant", "vector",
}


def walk_sources(root):
    base = os.path.dirname(root)
    for folder, _, names in sorted(os.walk(root)):
        for name in sorted(names):
            path = os.path.join(folder, name)
            try:
                with open(path, encoding="utf-8") as source:
                    yield os.path.relpath(path, base).replace(os.sep, "/"), source.read()
            except UnicodeDecodeError:
                continue


def angle_violations(relative, text):
    return [f"{relative} includes <{header}>, which is not the C++ standard library"
            for header in ANGLE.findall(text) if header not in STANDARD]


def violations(protocols=PROTOCOLS):
    return [violation for relative, text in walk_sources(protocols)
            for violation in angle_violations(relative, text)]


def main():
    found = violations()
    for violation in found:
        print(violation, file=sys.stderr)
    if found:
        print(f"FAIL: {len(found)} includes reach past the C++ standard library",
              file=sys.stderr)
        return 1
    print("OK: every angle include under firmware/protocols/ is the C++ standard library.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
