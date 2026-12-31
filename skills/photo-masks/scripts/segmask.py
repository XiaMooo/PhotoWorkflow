"""Convert white-selected PNG coverage to LightCraft 0.24 SegMask."""

import base64
import zlib
import numpy as np
from PIL import Image


def native(path, size):
    with Image.open(path) as im:
        if im.mode != "L" or im.size != tuple(size):
            raise ValueError("Expected aligned L mask")
        side = min(max(size), 1024)
        a = (
            np.asarray(
                im.resize((side, side), Image.Resampling.BILINEAR), dtype=np.float64
            )
            / 255
        )
    if a.min() == a.max():
        raise ValueError("constant mask")
    p = np.clip(a, 1e-8, 1 - 1e-8)
    q = np.clip(np.rint(8 * np.log(p / (1 - p))), -127, 127).astype(np.int8)
    z = zlib.compress(q.tobytes(), level=8, wbits=-15)
    return dict(
        kind="prompt",
        text="ONNX " + path.stem,
        seg=dict(side=side, data=base64.b64encode(z).decode("ascii")),
    )
