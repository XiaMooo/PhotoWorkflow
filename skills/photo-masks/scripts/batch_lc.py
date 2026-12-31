"""Import aligned masks as LightCraft segmentations or brush strokes."""

import argparse
import hashlib
import json
from pathlib import Path
import numpy as np
from PIL import Image
from lc_bridge import Bridge
from segmask import native


def brush(path, size):
    grid = min(1536, max(size)) if path.stem in ("eyes", "lips") else 320
    with Image.open(path) as im:
        if im.size != tuple(size) or im.mode != "L":
            raise ValueError(path)
        w, h = [max(1, round(grid * n / max(size))) for n in size]
        arr = np.asarray(im.resize((w, h), Image.Resampling.LANCZOS)) >= 128
    if arr.all() or not arr.any():
        raise ValueError("Empty or full " + str(path))
    strokes = []
    for y, row in enumerate(arr):
        edges = np.flatnonzero(np.diff(np.pad(row, 1)))
        for left, right in edges.reshape(-1, 2):
            points = [
                dict(x=float(x) / w, y=(y + 0.5) / h) for x in (left + 0.5, right - 0.5)
            ]
            strokes.append(
                dict(
                    points=points,
                    size=1.15 / grid if grid != 320 else 1.35 / grid,
                    flow=100.0,
                    density=100.0,
                    feather=20.0,
                    erase=False,
                    auto_mask=False,
                )
            )
    return dict(kind="brush", strokes=strokes)


def main():
    p = argparse.ArgumentParser()
    p.add_argument("target", type=Path)
    p.add_argument("folder", type=Path)
    p.add_argument("backup", type=Path)
    p.add_argument("parts", nargs="+")
    p.add_argument(
        "--brush", action="store_true", help="Use legacy brush approximation"
    )
    p.add_argument("--addr", default="127.0.0.1:7980")
    a = p.parse_args()
    r = json.loads((a.folder / "masks.json").read_text())
    f = a.target.resolve(strict=True)
    with a.target.open("rb") as fp:
        if (
            r.get("sha256")
            and hashlib.file_digest(fp, "sha256").hexdigest() != r["sha256"]
        ):
            p.error("Source file changed")
    if Path(r["source"]).resolve() != f:
        p.error("Mask source mismatch")
    c = Bridge(a.addr).call

    def active():
        s = c("doc_inspect")["library"]["selection"]
        if s["ids"] != [s["active"]]:
            raise RuntimeError("Select one photo")
        return s["active"]

    i = active()
    (photo,) = [
        v
        for v in c("query_photos", filter={"text": f.stem}, limit=500)["photos"]
        if v["id"] == i and v["path"] == str(f)
    ]
    if [photo["width"], photo["height"]] != r["size"]:
        raise ValueError("Size mismatch")
    d = c("get_develop", id=i)
    crop = d["crop"]
    g = d["geometry"]
    if (
        crop["flip_h"]
        or crop["flip_v"]
        or crop["geometry"] != {"angle": 0, "rect": dict(x0=0, y0=0, x1=1, y1=1)}
        or g["scale"] != 100
        or g["upright"] != "off"
        or g["upright_transform"]
        or any(
            g[k]
            for k in [
                "horizontal",
                "vertical",
                "rotate",
                "aspect",
                "offset_x",
                "offset_y",
            ]
        )
        or d["orientation"] != "Normal"
        or d["optics"]["lens_profile"]
        or d["optics"]["distortion"]
    ):
        raise RuntimeError("Transformed image needs independent geometry verification")
    old = d["masks"]
    masks = list(old)
    for key in dict.fromkeys(a.parts):
        if key not in r["coverage"]:
            raise ValueError(key)
        name = "ONNX " + key
        if any(m["name"] == name for m in masks):
            raise ValueError("Already exists " + name)
        idx = max([0] + [m["id"] for m in masks]) + 1
        shape = (brush if a.brush else native)(a.folder / (key + ".png"), r["size"])
        masks.append(
            dict(
                id=idx,
                name=name,
                visible=True,
                on_photo=True,
                invert=False,
                adjust={"exposure": 0.0},
                components=[dict(invert=False, op="add", shape=shape)],
            )
        )
    if len(masks) > 62:
        raise ValueError("Too many masks")
    with a.backup.open("x") as out:
        json.dump(dict(id=i, path=str(f), develop=d), out)
    if active() != i or c("get_develop", id=i) != d:
        raise RuntimeError("Edits changed")
    c("set_develop", id=i, settings={"masks": masks}, label="ONNX masks")
    new = c("get_develop", id=i)
    if (
        {**new, "masks": old} != d
        or new["masks"][: len(old)] != old
        or len(new["masks"]) != len(masks)
    ):
        raise RuntimeError("Verify existing state")
    for actual, expected in zip(new["masks"][len(old) :], masks[len(old) :]):
        shape = actual["components"][0]["shape"]
        requested = expected["components"][0]["shape"]
        mismatch = (
            len(shape["strokes"]) != len(requested["strokes"])
            if a.brush
            else shape != requested
        )
        if (
            actual["name"] != expected["name"]
            or actual["adjust"]["exposure"]
            or mismatch
        ):
            raise RuntimeError("Mask readback mismatch")
        print(
            actual["name"],
            actual["id"],
            shape["kind"],
            len(shape["strokes"]) if a.brush else shape["seg"]["side"],
        )


if __name__ == "__main__":
    main()
