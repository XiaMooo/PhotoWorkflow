"""Measure relative EV and angle changes. Hold out whole photographs, not individual perturbations."""

import argparse
import numpy as np
from pathlib import Path
from PIL import Image
from local_onnx import Run, read, rgb, chw


def sweep(im, exp, rot):
    x = rgb(im, 384) / 255
    linear = np.where(x <= 0.04045, x / 12.92, ((x + 0.055) / 1.055) ** 2.4)
    b = im.convert("L").resize((512, 512))
    y = []
    angles = []
    for stop in (-1, -0.5, 0, 0.5, 1):
        z = np.clip(linear * 2**stop, 0, 1)
        enc = np.where(z <= 0.0031308, z * 12.92, 1.055 * z ** (1 / 2.4) - 0.055)
        y.append(exp(chw(enc))[0][0].tolist())
        a = np.asarray(
            b.rotate(stop * 10, Image.Resampling.BICUBIC).crop((64, 64, 448, 448)),
            np.float32,
        )
        angles.append(rot(a[None, :, :, None] / 255)[0][0].tolist())
    return dict(exposure=y, rotation=angles)


def evaluate(y, scale):
    # Input is the vector difference from the unmodified image.
    x = np.array(y, dtype=float)
    x = x - x[:, 2:3, :]
    target = np.array([-1, -0.5, 0, 0.5, 1]) * scale
    pred = []
    for i in range(len(x)):
        train = np.delete(x, i, axis=0).reshape(-1, x.shape[-1])
        truth = np.tile(target, len(x) - 1)
        reg = 0.01 * np.trace(train.T @ train) / train.shape[1] + 1e-10
        weights = np.linalg.solve(
            train.T @ train + reg * np.eye(train.shape[1]), train.T @ truth
        )
        pred.append(x[i] @ weights)
    pred = np.array(pred)
    err = np.abs(pred - target)[:, [0, 1, 3, 4]]
    return dict(
        mae=err.mean(),
        p90=np.percentile(err, 90),
        baseline=scale * 0.75,
        monotonic=int((np.diff(pred, axis=1) > 0).all(axis=1).sum()),
        predictions=pred.tolist(),
    )


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("out", type=Path)
    p.add_argument("images", nargs="+", type=Path)
    args = p.parse_args()
    if len(args.images) < 3:
        p.error("need three or more independent images")
    run = Run(args.out)
    exp = run.model("MatchLookExp")
    rot = run.model("autoRotation")
    rows = [sweep(read(f), exp, rot) for f in args.images]
    for key, scale in [("exposure", 1), ("rotation", 10)]:
        scores = evaluate([x[key] for x in rows], scale)
        print(key, {k: v for k, v in scores.items() if k != "predictions"}, flush=True)
        run.save(samples=rows, **{key: scores})
