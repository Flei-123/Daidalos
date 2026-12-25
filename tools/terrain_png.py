"""Heights and layer weights of a terrain as the PNGs terrain.heights and terrain.weights read best."""
import struct
import zlib

import numpy as np

GREY, RGBA = 0, 6       # colour types of the format


def write_heights(path, heights):
    """Returns the props that give the picture its metres back."""
    low, high = float(heights.min()), float(heights.max())
    _write_png(path, np.rint((heights - low) / (high - low) * 65535).astype(">u2")[..., None], GREY)
    return {"terrain.low": low, "terrain.high": high}


def write_weights(path, shares):
    """`shares`: rows x columns x 4, the layers in their order, together 1 or less."""
    _write_png(path, np.rint(np.clip(shares, 0, 1) * 255).astype(np.uint8), RGBA)


def _write_png(path, values, color):
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    # the difference to the left neighbour packs far better than the value
    left = np.zeros_like(values)
    left[:, 1:] = values[:, :-1]
    rows = len(values)
    plain, before = (np.ascontiguousarray(v).view(np.uint8).reshape(rows, -1) for v in (values, left))
    lines = np.empty((rows, 1 + plain.shape[1]), np.uint8)
    lines[:, 0] = 1
    lines[:, 1:] = plain - before
    head = struct.pack(">IIBBBBB", values.shape[1], rows, 8 * values.itemsize, color, 0, 0, 0)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", head) + chunk(b"IDAT", zlib.compress(lines.tobytes(), 6)) +
                chunk(b"IEND", b""))
