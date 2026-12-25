#!/usr/bin/env python3
import re

SLOT = re.compile(r"\bslot0_partition: partition@\w+ \{[^}]*?\breg = <\s*(0x[0-9a-f]+|\d+)\s+(0x[0-9a-f]+|\d+)\s*>",
                  re.IGNORECASE)


def slot0(devicetree):
    found = SLOT.findall(devicetree)
    if len(found) != 1:
        raise ValueError(f"the devicetree has {len(found)} slot0_partition, not 1")
    start, size = found[0]
    return int(start, 0), int(size, 0)
