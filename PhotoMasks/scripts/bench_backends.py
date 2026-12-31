import time
import statistics
import numpy as np
import onnxruntime as ort
from local_onnx import ROOT, MODELS, read, rgb, chw
from cv_backend import Net
from pathlib import Path

im = read(Path("fixtures/neutral.jpg"))


def bench(fn):
    fn()
    t = []
    for _ in range(5):
        start = time.perf_counter()
        y = fn()
        t.append(1000 * (time.perf_counter() - start))
    return y, statistics.median(t)


for k, n in [
    ("skinMasking", 512),
    ("subjectMasking", 320),
    ("faceMesh", 256),
    ("similarity", 224),
    ("MatchLookExp", 384),
]:
    path = ROOT / MODELS[k]["path"]
    opts = ort.SessionOptions()
    opts.intra_op_num_threads = 4
    s = ort.InferenceSession(str(path), opts, providers=["CPUExecutionProvider"])
    x = rgb(im, n)
    if k != "similarity":
        x /= 255
    x = x[None] if k in ["skinMasking", "similarity"] else chw(x)
    name = s.get_outputs()[0].name
    a, t = bench(lambda: s.run([name], {s.get_inputs()[0].name: x})[0])
    print(k, name, a.shape, "ORT", round(t, 2), flush=True)
    try:
        net = Net(path)
        b, u = bench(lambda: net.run(x, name, a.shape))
        print(
            "DNN",
            round(u, 2),
            "max",
            np.abs(a - b).max(),
            "mean",
            np.abs(a - b).mean(),
            flush=True,
        )
    except Exception as exc:
        print(str(exc)[:380], flush=True)
