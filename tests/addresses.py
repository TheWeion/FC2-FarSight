"""Every address the plugin asks FCSE for has to be in the table inside FCSE.exe: one that is not gives null, which no log tells.

    python3 addresses.py <FCSE.exe> <src>
"""

import re
import struct
import sys
from pathlib import Path


def table(exe: bytes) -> dict[int, int]:
    """The Steam build's addresses with the GOG build's, 0 where that has none. The format is FCSE's address_library.cpp's."""
    for at in (m.start() for m in re.finditer(rb"(?s)(?=.{4}\x01\x00\x00\x00.{12}1\.\d)", exe)):
        count, payload = struct.unpack_from("<II", exe, at + 8)
        if not 10_000 < count < 1_000_000 or not count < payload < 10 * count:
            continue
        read, values = iter(exe[at + 84 : at + 84 + payload]), []
        for byte in read:
            value, shift = byte & 127, 7
            while byte & 128:
                byte = next(read)
                value |= (byte & 127) << shift
                shift += 7
            values.append(value)
        steam = slide = 0
        found = {}
        for step, other in zip(values[::2], values[1::2]):
            steam += step >> 1 ^ -(step & 1)
            if other:
                slide += other - 1 >> 1 ^ -(other - 1 & 1)
            found[steam] = steam + slide if other else 0
        assert len(found) == count
        return found
    sys.exit("addresses: no table in FCSE.exe")


known = table(Path(sys.argv[1]).read_bytes())
asked = {
    int(rva, 16): source.name
    for source in Path(sys.argv[2]).glob("*.*")
    for rva in re.findall(r"Uplay\((0x[0-9A-Fa-f]+)\)", source.read_text())
}
missing = [f"{source}: 0x{rva:08X}" for rva, source in sorted(asked.items()) if not known.get(rva)]
assert len(asked) > 50
if missing:
    sys.exit("addresses FCSE does not know in both builds:\n  " + "\n  ".join(missing))
print(f"addresses: all {len(asked)} known")
