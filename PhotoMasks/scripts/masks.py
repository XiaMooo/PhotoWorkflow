"""Local mask inference from a geometrically matched sRGB image."""

import argparse
import json
import os
from pathlib import Path
import numpy as np
import onnxruntime as ort
from PIL import Image, ImageFilter, ImageOps

p = argparse.ArgumentParser()
p.add_argument("preview", type=Path)
p.add_argument("output", type=Path)
p.add_argument(
    "parts",
    nargs="+",
    choices=[
        "face",
        "skin",
        "body",
        "hair",
        "clothes",
        "person",
        "subject",
        "background",
    ],
)
p.add_argument("--backend", choices=("ort", "opencv"), default="ort")
p.add_argument(
    "--feather",
    type=float,
    default=1.25,
    help="Gaussian radius in model grid pixels (0 disables)",
)
p.add_argument("--size", nargs=2, type=int, metavar=("W", "H"))
p.add_argument(
    "--root",
    type=Path,
    default=os.environ.get(
        "C1_MODELS",
        Path(__file__).resolve().parents[1] / "AIModels",
    ),
)
args = p.parse_args()
if not 0 <= args.feather <= 64:
    p.error("feather must be in [0,64]")
im = ImageOps.exif_transpose(Image.open(args.preview)).convert("RGB")
size = tuple(args.size or im.size)
if min(size) < 1 or abs(size[0] * im.height / size[1] - im.width) > 2:
    p.error("preview and output aspect mismatch")
if args.output.exists():
    p.error("choose a fresh output directory")
opts = ort.SessionOptions()
opts.log_severity_level = 3
opts.intra_op_num_threads = 4


def infer(model, n):
    path = args.root / "Common" / model
    if not path.is_file():
        raise FileNotFoundError(path)
    x = np.asarray(im.resize((n, n)), np.float32) / 255
    if n == 320:
        x = x.transpose(2, 0, 1)
    if args.backend == "opencv":
        from cv_backend import Net

        name, shape = (
            ("2073", (1, 1, 320, 320)) if n == 320 else ("Identity", (1, 512, 512, 6))
        )
        out = Net(path).run(x[None], name, shape)[0]
    else:
        session = ort.InferenceSession(
            str(path), opts, providers=["CPUExecutionProvider"]
        )
        out = session.run(None, {session.get_inputs()[0].name: x[None]})[0][0]
    if not np.isfinite(out).all():
        raise ValueError("invalid prediction")
    return out


masks = {}
parts = {
    "face": [3],
    "skin": [2, 3],
    "body": [2],
    "hair": [1],
    "clothes": [4],
    "person": [1, 2, 3, 4, 5],
}
if set(args.parts) & parts.keys():
    y = infer("PeopleMasking/skinMasking.onnx", 512)
    if y.shape != (512, 512, 6):
        raise ValueError(y.shape)
    prob = np.exp(y - y.max(axis=2, keepdims=True))
    prob /= prob.sum(axis=2, keepdims=True)
    for key in set(args.parts) & parts.keys():
        masks[key] = np.clip((prob[:, :, parts[key]].sum(-1) - 0.12) / 0.73, 0, 1)
if set(args.parts) & {"background", "subject"}:
    y = infer("SubjectMasking/subjectMasking.onnx", 320)
    if y.shape != (1, 320, 320):
        raise ValueError(y.shape)
    masks.update(subject=y[0], background=1 - y[0])
args.output.mkdir(parents=True)
report = dict(
    source=str(args.preview.resolve()),
    size=size,
    coverage={},
    backend=args.backend,
    feather=args.feather,
)
for part in dict.fromkeys(args.parts):
    m = Image.fromarray(np.uint8(np.rint(255 * np.clip(masks[part], 0, 1)))).filter(
        ImageFilter.GaussianBlur(args.feather)
    )
    report["coverage"][part] = round(float(np.asarray(m).mean() / 255), 4)
    m = m.resize(size, Image.Resampling.BILINEAR)
    m.save(args.output / (part + ".png"))
    a = Image.new("RGBA", size, "white")
    a.putalpha(m)
    a.save(args.output / (part + "-alpha.png"))
(args.output / "masks.json").write_text(json.dumps(report, indent=2))
print(json.dumps(report))
