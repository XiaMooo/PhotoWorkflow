"""Local reproducible model probes, no editor interaction."""

import argparse
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageOps
from local_onnx import Run, read, rgb, chw
from detail import detect, decode, select


def cosine(a, b):
    return float(np.dot(a.ravel(), b.ravel()) / (np.linalg.norm(a) * np.linalg.norm(b)))


def look(r, im):
    result = {}
    for mode in ["Brightness", "Exp", "Bw", "Color"]:
        infer = r.model("MatchLook" + mode)
        x = rgb(im, 224 if mode == "Bw" else 384) / 255
        linear = np.where(x <= 0.04045, x / 12.92, ((x + 0.055) / 1.055) ** 2.4)
        result[mode] = {}
        for name, mul in [
            ("base", 1),
            ("minus1", 0.5),
            ("plus1", 2),
            ("cool", [0.8, 1, 1.25]),
            ("warm", [1.25, 1, 0.8]),
        ]:
            y = np.clip(linear * np.float32(mul), 0, 1)
            z = np.where(y <= 0.0031308, y * 12.92, 1.055 * y ** (1 / 2.4) - 0.055)
            result[mode][name] = infer(chw(z))[0][0].tolist()
        r.save(match=result)


def rank(r, im, others):
    model = r.model("similarity")
    base = model(rgb(im, 224)[None])[0]

    def compare(i):
        return cosine(base, model(rgb(i, 224)[None])[0])

    scores = {str(p): compare(read(p)) for p in others}
    r.save(
        ranking=sorted(scores.items(), key=lambda kv: -kv[1]),
        controls=dict(
            same=compare(im),
            half=compare(im.resize(tuple(d // 2 for d in im.size))),
            mirror=compare(ImageOps.mirror(im)),
            blank=compare(Image.new("RGB", im.size, "gray")),
        ),
    )


def rotation(r, im):
    model = r.model("autoRotation")
    a = im.convert("L").resize((512, 512))
    result = {}
    for angle in [-10, -5, 0, 5, 10]:
        x = np.asarray(
            a.rotate(angle, Image.Resampling.BICUBIC).crop((64, 64, 448, 448)),
            np.float32,
        )
        result[angle] = model(x[None, :, :, None] / 255)[0][0].tolist()
    r.save(rotation=result)


def peak(y, size):
    # YOLOX-style grid hypothesis, validated on translated synthetic spots only.
    index = int(np.argmax(y[:, 4] * y[:, 5]))
    cell = index
    for stride in (8, 16, 32):
        width = 416 // stride
        if cell < width**2:
            break
        cell -= width**2
    v = y[index]
    xy = (v[:2] + [cell % width, cell // width]) * stride * np.array(size) / 416
    return dict(score=float(v[4] * v[5]), center=xy.tolist(), row=v.tolist())


def repair(r, im):
    # Artificial dark blemish in a 278px central patch
    x, y = im.width // 2, im.height // 2
    clean = im.crop((x - 139, y - 139, x + 139, y + 139))
    dirty = clean.copy()
    ImageDraw.Draw(dirty).ellipse((134, 134, 144, 144), fill=(40, 30, 20))
    model = r.model("blemishRemoval")
    gt = rgb(clean, 278)[32:-32, 32:-32]
    yy, xx = np.indices(gt.shape[:2])
    center = (yy - 107) ** 2 + (xx - 107) ** 2 < 64
    errors = {}

    def record(name, v):
        err = np.abs(v - gt)
        errors[name] = [float(err[center].mean()), float(err[~center].mean())]
        Image.fromarray(np.uint8(np.clip(v, 0, 255))).save(r.out / (name + ".png"))

    record("clean", gt)
    record("dirty", rgb(dirty, 278)[32:-32, 32:-32])
    for scale in [1, 255]:
        for name, patch in [("dirty", dirty), ("clean", clean)]:
            out = model(chw(rgb(patch, 278) / scale))[0][0].transpose(1, 2, 0) * scale
            record(f"{name}-{scale}", out)
    r.save(mae_center_outside=errors)
    for key in ["dust", "beautyMarks"]:
        detect_spots = r.model(key)
        results = {}
        for name, patch in [("whole", im), ("clean", clean), ("dirty", dirty)]:
            y = detect_spots(chw(rgb(patch, 416) / 255))[0][0]
            results[name] = y[np.argsort(-(y[:, 4] * y[:, 5]))[:3]].tolist()
        for x, y in [(139, 139), (70, 91), (180, 203), (0, 0)]:
            patch = clean.copy()
            if x:
                ImageDraw.Draw(patch).ellipse(
                    (x - 5, y - 5, x + 5, y + 5), fill=(40, 30, 20)
                )
            results[f"rgb255-{x}-{y}"] = peak(
                detect_spots(chw(rgb(patch, 416)))[0][0], patch.size
            )
        r.save(**{key: results})


def variants(r, im):
    for key, alt, n in [
        ("similarity", "similarityFP16", 224),
        ("skinMasking", "skinMaskingFP16", 512),
        ("subjectMasking", "subjectMaskingFP16", 320),
        ("faceDetection", "FaceDetectionFP16", 640),
        ("eSamEncoderPreUInt8", "eSamEncoderPreFP16", 1024),
    ]:
        x = rgb(im, n)
        if n == 640:
            size = tuple(round(640 * d / max(im.size)) for d in im.size)
            x[:] = 0
            x[: size[1], : size[0]] = im.resize(size)
        data = {
            224: lambda: x[None],
            512: lambda: x[None] / 255,
            320: lambda: chw(x / 255),
            640: lambda: chw(x / 255),
            1024: lambda: x,
        }[n]()
        a = r.model(key)(data)
        b = r.model(alt)(data)
        r.save(
            **{
                alt: [
                    dict(cosine=cosine(i, j), mae=float(np.abs(i - j).mean()))
                    for i, j in zip(a, b, strict=True)
                ]
            }
        )


def stress(r, im):
    det = r.model("faceDetection")
    small = im.resize((400, 600))
    pair = Image.new("RGB", (800, 600))
    pair.paste(small)
    pair.paste(ImageOps.mirror(small), (400, 0))
    occluded = small.copy()
    ImageDraw.Draw(occluded).rectangle((40, 160, 260, 250), "black")
    r.save(
        counts={
            k: len(detect(i, det))
            for k, i in [
                ("half", small),
                ("pair", pair),
                ("occluded", occluded),
                ("blank", Image.new("RGB", small.size, "gray")),
                ("background", small.crop((310, 0, 400, 200))),
            ]
        }
    )
    enc = r.model("eSamEncoderPreUInt8")
    dec = r.model("eSamDecoder")
    masks = []
    for scale in [1, 2]:
        size = tuple(d // scale for d in im.size)
        pts = [(1100 // scale, 1400 // scale, 1), (1100 // scale, 3000 // scale, 0)]
        y, s = decode(dec, enc(rgb(im.resize(size), 1024))[0], size, pts)
        best, valid = select(y, s, size, pts)
        r.save(
            **{
                str(scale): dict(
                    points=pts, selected=best, valid=valid, scores=s.tolist()
                )
            }
        )
        if best is None:
            raise ValueError("no consistent mask")
        m = Image.fromarray(y[best]).resize(im.size, Image.Resampling.BILINEAR)
        masks.append(np.asarray(m) > 0)
        Image.fromarray(masks[-1]).save(r.out / f"point-{scale}.png")
    a, b = masks
    r.save(iou=float((a & b).sum() / (a | b).sum()))


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("preview", type=Path)
    p.add_argument("output", type=Path)
    p.add_argument("--compare", type=Path, nargs="+")
    args = p.parse_args()
    im = read(args.preview)
    r = Run(args.output)
    r.save(source=str(args.preview.resolve()), size=im.size)
    rank(r, im, args.compare or [])
    if not args.compare:
        for task in [look, rotation, repair, stress, variants]:
            print(task.__name__, flush=True)
            task(r, im)
