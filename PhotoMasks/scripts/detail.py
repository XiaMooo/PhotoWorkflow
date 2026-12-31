"""Experimental face and point masks on EXIF-oriented sRGB previews."""

import argparse
import json
import sys
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFilter
from pack_masks import digest
from local_onnx import Run, read, rgb, chw


def detect(im, model):
    scale = 640 / max(im.size)
    w, h = [max(1, round(d * scale)) for d in im.size]
    canvas = np.zeros((640, 640, 3), np.float32)
    canvas[:h, :w] = np.asarray(im.resize((w, h)))
    box, conf, pts = [x[0] for x in model(chw(canvas / 255))]
    anchors = []
    for step in (8, 16, 32):
        for y in range(0, 640, step):
            for x in range(0, 640, step):
                for a in (2, 4):
                    anchors.append((x + step / 2, y + step / 2, a * step * step / 8))
    if len(anchors) != len(box):
        raise ValueError("unexpected detector output")
    faces = []
    for i in np.argsort(-conf[:, 1]):
        if conf[i, 1] < 0.8:
            break
        x, y, size = anchors[i]
        c = np.array([x, y]) + box[i, :2] * 0.1 * size
        d = size * np.exp(0.2 * box[i, 2:])
        k = np.array([x, y]) + pts[i].reshape(5, 2) * 0.1 * size
        ratio = np.array(im.size) / [w, h]
        lo, hi = (c - d / 2) * ratio, (c + d / 2) * ratio
        if not (0 < c[0] < w and 0 < c[1] < h):
            continue
        for f in faces:
            left, r = np.array(f["box"])
            inter = np.maximum(0, np.minimum(hi, r) - np.maximum(lo, left)).prod()
            if inter > 0.4 * ((hi - lo).prod() + (r - left).prod() - inter):
                break
        else:
            faces.append(
                dict(
                    box=[lo.tolist(), hi.tolist()],
                    points=(k * ratio).tolist(),
                    score=float(conf[i, 1]),
                )
            )
    return faces


def frame(center, side, eyes, n):
    x, y = eyes[1] - eyes[0]
    if np.hypot(x, y) < 1:
        raise ValueError("degenerate eye axis")
    m = np.array([[x, -y], [y, x]]) * side / (np.hypot(x, y) * n)
    return np.column_stack([m, center - m @ [n / 2, n / 2]])


def crop(im, m, n):
    return im.transform(
        (n, n), Image.Transform.AFFINE, m.flatten(), Image.Resampling.BICUBIC
    )


def decode(dec, embedding, size, points):
    if not 1 <= len(points) <= 6 or not any(label == 1 for x, y, label in points):
        raise ValueError("need a positive point and at most six points")
    coords = np.full((1, 1, 80, 2), -1, "f")
    labels = np.full((1, 1, 80), -1, "f")
    for i, (x, y, label) in enumerate(points):
        if not (0 <= x < size[0] and 0 <= y < size[1] and label in (0, 1)):
            raise ValueError("invalid point")
        coords[0, 0, i] = x, y
        labels[0, 0, i] = label
    logits, scores = dec(
        dict(
            image_embeddings=embedding,
            point_coords=coords,
            point_labels=labels,
            orig_im_size=np.float32(size[::-1]),
        )
    )
    return logits[0, 0], scores[0, 0]


POLYS = {
    "eyes": [
        [33, 7, 163, 144, 145, 153, 154, 155, 133, 173, 157, 158, 159, 160, 161, 246],
        [
            362,
            382,
            381,
            380,
            374,
            373,
            390,
            249,
            263,
            466,
            388,
            387,
            386,
            385,
            384,
            398,
        ],
    ],
    "lips": [
        [
            61,
            185,
            40,
            39,
            37,
            0,
            267,
            269,
            270,
            409,
            291,
            375,
            321,
            405,
            314,
            17,
            84,
            181,
            91,
            146,
        ],
        [
            78,
            191,
            80,
            81,
            82,
            13,
            312,
            311,
            310,
            415,
            308,
            324,
            318,
            402,
            317,
            14,
            87,
            178,
            88,
            95,
        ],
    ],
}


def export(run, im, key, m):
    coverage = run.report.setdefault("coverage", {})
    coverage[key] = float(np.asarray(m).mean() / 255)
    if not 0 < coverage[key] < 1:
        raise ValueError("empty or full mask")
    m.save(run.out / f"{key}.png")
    a = Image.new("RGBA", im.size, "white")
    a.putalpha(m)
    a.save(run.out / f"{key}-alpha.png")


def portrait(run, im, index, parse):
    faces = detect(im, run.model("faceDetection"))
    run.save(faces=faces, index=index)
    if not 0 <= index < len(faces):
        raise ValueError("no such face, see report")
    f = faces[index]
    low, h = np.array(f["box"])
    m = frame((low + h) / 2, max(h - low) * 1.45, np.array(f["points"][:2]), 256)
    face = crop(im, m, 256)
    raw, a, b = run.model("faceMesh")(chw(rgb(face, 256) / 255))
    p = raw.reshape(478, 3)[:, :2] @ m[:, :2].T + m[:, 2]
    eyes = p[[468, 473]]
    gap = np.linalg.norm(eyes[1] - eyes[0])
    run.save(
        mesh_to_image=m.tolist(),
        mesh_xy=p.tolist(),
        presence_logit=a.item(),
        aux=b.item(),
    )
    residual = float(np.linalg.norm(eyes - f["points"][:2], axis=1).max() / max(gap, 1))
    run.save(eye_error_fraction=residual)
    if a.item() < 0 or gap < 16 or residual > 0.20:
        run.save(error="unreliable mesh")
        raise ValueError("unreliable mesh")
    overlay = im.copy()
    for key, polys in POLYS.items():
        mask = Image.new("L", im.size)
        for i, ids in enumerate(polys):
            xy = [tuple(pt) for pt in p[ids]]
            ImageDraw.Draw(mask).polygon(xy, fill=0 if key == "lips" and i else 255)
            ImageDraw.Draw(overlay).line(
                xy + [xy[0]], fill="lime", width=max(1, round(gap / 250))
            )
        export(run, im, key, mask)
    overlay.save(run.out / "outline.png")
    if parse:
        # Antialias downsampling. The direct 513 crop lost fine classes on the fixture.
        center = 0.65 * eyes.mean(0) + 0.35 * p[[61, 291]].mean(0)
        mat = frame(center, 2.75 * gap, eyes, 513)
        large = frame(center, 2.75 * gap, eyes, 2048)
        aligned = (
            crop(im, large, 2048)
            .resize((513, 513))
            .filter(ImageFilter.GaussianBlur(0.8))
        )
        aligned.save(run.out / "aligned.png")
        v = ((rgb(aligned, 513)[:, :, ::-1] - [104, 117, 123]) / 58).astype("f")
        model = run.model("faceParsingFP16")
        # Hypothesized left/right pairs, keep these labels diagnostic only.
        flip = [0, 1, 3, 2, 5, 4, 6, 7, 8, 9, 10, 11, 12, 13]
        logits = model(chw(v))[0][0] + model(chw(v[:, ::-1]))[0][0][flip, :, ::-1]
        labels = Image.fromarray(logits.argmax(0).astype("uint8"))
        labels.point(lambda x: min(x * 18, 255)).save(run.out / "aligned-classes.png")
        inv = np.linalg.inv(np.vstack([mat, [0, 0, 1]]))[:2]
        classes = labels.transform(im.size, Image.Transform.AFFINE, inv.flatten())
        classes.save(run.out / "classes.png")
        overlaps = {}
        for part, ids in [("eyes", [4, 5]), ("lips", [7, 9])]:
            with Image.open(run.out / f"{part}.png") as mask:
                ref = np.asarray(mask) > 0
            pred = np.isin(np.asarray(classes), ids)
            overlaps[part] = float((pred & ref).sum() / (pred | ref).sum())
        run.save(parser_mesh_iou=overlaps)
        run.save(
            parser_to_image=mat.tolist(),
            parser_counts=np.bincount(
                np.asarray(labels).ravel(), minlength=14
            ).tolist(),
        )
    run.save()


def select(logits, scores, size, points):
    valid = []
    choices = []
    for i, v in enumerate(logits):
        m = Image.fromarray(v).resize(size, Image.Resampling.BILINEAR)
        valid.append(
            all((m.getpixel((x, y)) > 0) == bool(label) for x, y, label in points)
        )
        if valid[-1]:
            choices.append(i)
    return max(choices, key=lambda i: scores[i], default=None), valid


def sam(run, im, points, candidate, dec, emb):
    logits, scores = decode(dec, emb, im.size, points)
    best, valid = select(logits, scores, im.size, points)
    if candidate is not None:
        best = candidate if valid[candidate] else None
    for i, v in enumerate(logits):
        Image.fromarray(np.uint8(v > 0) * 255).save(run.out / f"candidate-{i}.png")
    run.save(points=points, scores=scores.tolist(), valid=valid, selected=best)
    if best is None:
        raise ValueError("prompt mismatch, refine points")
    m = Image.fromarray(logits[best]).resize(im.size, Image.Resampling.BILINEAR)
    export(run, im, "selection", Image.fromarray(np.uint8(np.asarray(m) > 0) * 255))
    run.save()


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    sub = cli.add_subparsers(dest="mode", required=True)
    for mode in ("face", "point"):
        cmd = sub.add_parser(mode)
        cmd.add_argument("preview", type=Path)
        cmd.add_argument("output", type=Path)
        if mode == "face":
            cmd.add_argument("--index", type=int, default=0)
            cmd.add_argument(
                "--parse", action="store_true", help="diagnostic classes only"
            )
        else:
            cmd.add_argument(
                "--point",
                type=int,
                nargs=3,
                action="append",
                metavar=("X", "Y", "LABEL"),
                required=False,
            )
            cmd.add_argument(
                "--interactive",
                action="store_true",
                help="read one JSON point list per line and reuse the embedding",
            )
            cmd.add_argument("--candidate", type=int, choices=range(3))
    args = cli.parse_args()
    im = read(args.preview)
    run = Run(args.output)
    run.save(
        size=im.size, source=str(args.preview.resolve()), sha256=digest(args.preview)
    )
    if args.mode == "face":
        portrait(run, im, args.index, args.parse)
    else:
        emb = run.model("eSamEncoderPreUInt8")(rgb(im, 1024))[0]
        dec = run.model("eSamDecoder")
        if not args.interactive:
            if not args.point:
                cli.error("provide --point X Y LABEL")
            sam(run, im, args.point, args.candidate, dec, emb)
        else:
            if args.point or args.candidate is not None:
                cli.error("send points over stdin in interactive mode")
            print("ready", flush=True)
            for i, line in enumerate(sys.stdin, 1):
                subrun = Run(run.out / f"round-{i:03}")
                subrun.save(
                    size=im.size,
                    parent="../report.json",
                    source=run.report["source"],
                    sha256=run.report["sha256"],
                )
                try:
                    points = json.loads(line)
                    if not isinstance(points, list) or not all(
                        isinstance(p, list)
                        and len(p) == 3
                        and all(type(v) is int for v in p)
                        for p in points
                    ):
                        raise ValueError("expected [[x,y,label],...]")
                    sam(subrun, im, points, None, dec, emb)
                    print(subrun.out / "selection.png", flush=True)
                except ValueError as exc:
                    subrun.save(error=str(exc))
                    print(f"round {i}: {exc}", flush=True)
                run.save(rounds=i)
