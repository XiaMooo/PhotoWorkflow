"""Run face detector and mesh checks on independent local previews."""

import argparse
from pathlib import Path
from detail import detect, portrait
from local_onnx import Run, read

p = argparse.ArgumentParser()
p.add_argument("out", type=Path)
p.add_argument("images", nargs="+", type=Path)
a = p.parse_args()
root = Run(a.out)
model = root.model("faceDetection")
summary = []
for path in a.images:
    im = read(path)
    faces = detect(im, model)
    key = path.stem.split("-")[-1]
    row = dict(
        source=str(path.resolve()),
        size=im.size,
        faces=len(faces),
        accepted=[],
        rejected={},
    )
    for i in range(len(faces)):
        run = Run(a.out / key / str(i))
        run.save(source=row["source"], size=im.size)
        try:
            portrait(run, im, i, False)
        except ValueError as err:
            row["rejected"][i] = str(err)
        else:
            row["accepted"].append(i)
    summary.append(row)
    print(key, im.size, len(faces), row["accepted"], flush=True)
root.save(scenes=summary)
