"""Local CPU sessions for PhotoMasks experiments."""

from pathlib import Path
import os
import sys
import json
import time
import hashlib
import numpy as np
import onnxruntime as ort
from PIL import Image, ImageOps

BASE = Path(__file__).resolve().parents[1]
ROOT = Path(os.environ.get("C1_MODELS", BASE / "AIModels"))
MODELS = {
    Path(r["path"]).stem: r for r in json.loads((BASE / "manifest.json").read_text())
}
ort.set_default_logger_severity(3)


def read(path):
    with Image.open(path) as im:
        return ImageOps.exif_transpose(im).convert("RGB")


def rgb(im, n):
    return np.asarray(im.resize((n, n)), np.float32)


def chw(x):
    return x.transpose(2, 0, 1)[None]


class Run:
    def __init__(self, out):
        out.mkdir(parents=True)
        self.out = out
        self.report = dict(
            command=sys.orig_argv,
            ort=ort.__version__,
            providers=ort.get_available_providers(),
            models={},
        )

    def save(self, **data):
        self.report.update(data)
        (self.out / "report.json").write_text(
            json.dumps(self.report, indent=2, allow_nan=False)
        )

    def model(self, key):
        info = MODELS[key]
        path = ROOT / info["path"]
        with path.open("rb") as f:
            if hashlib.file_digest(f, "sha256").hexdigest() != info["sha256"]:
                raise ValueError(path)
        opts = ort.SessionOptions()
        opts.intra_op_num_threads = 4
        s = ort.InferenceSession(str(path), opts, providers=["CPUExecutionProvider"])
        log = self.report["models"][key] = dict(
            **info, backend=s.get_providers(), calls=[]
        )

        def infer(x):
            if not isinstance(x, dict):
                x = {s.get_inputs()[0].name: x}
            t = time.perf_counter()
            ys = s.run(None, x)
            if any(not np.isfinite(y).all() for y in ys):
                raise ValueError(key)
            log["calls"].append(
                dict(
                    ms=round((time.perf_counter() - t) * 1000, 2),
                    inputs={
                        k: [v.shape, float(v.min()), float(v.max())]
                        for k, v in x.items()
                    },
                    outputs=[[y.shape, float(y.min()), float(y.max())] for y in ys],
                )
            )
            return ys

        return infer
