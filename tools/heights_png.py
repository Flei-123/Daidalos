"""Heights as a 16 bit grey PNG, the format terrain.heights reads best."""
import struct
import zlib

import numpy as np


def write_heights(path, heights):
    """Returns the props that give the picture its metres back."""
    low, high = float(heights.min()), float(heights.max())
    _write_png16(path, np.rint((heights - low) / (high - low) * 65535))
    return {"terrain.low": low, "terrain.high": high}


def _write_png16(path, values):
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    rows = values.astype(">u2")
    # the difference to the left neighbour packs far better than the height
    left = np.zeros_like(rows)
    left[:, 1:] = rows[:, :-1]
    plain, before = rows.view(np.uint8), left.view(np.uint8)
    lines = np.empty((len(rows), 1 + plain.shape[1]), np.uint8)
    lines[:, 0] = 1
    lines[:, 1:] = plain - before
    head = struct.pack(">IIBBBBB", rows.shape[1], rows.shape[0], 16, 0, 0, 0, 0)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", head) + chunk(b"IDAT", zlib.compress(lines.tobytes(), 6)) +
                chunk(b"IEND", b""))
