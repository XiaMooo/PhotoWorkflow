"""Bundle independently verified masks from one photo for editor import."""

import argparse
import json
import hashlib
import shutil
from pathlib import Path
from PIL import Image, ImageOps
import numpy as np


def digest(path):
    with path.open("rb") as fp:
        return hashlib.file_digest(fp, "sha256").hexdigest()


def pack(target, out, folders):
    target = target.resolve(strict=True)
    with Image.open(target) as im:
        size = list(ImageOps.exif_transpose(im).size)
    sha = digest(target)
    report = dict(source=str(target), sha256=sha, size=size, coverage={}, reports={})
    files = []
    for folder in folders:
        source = folder / "report.json"
        if not source.is_file():
            source = folder / "masks.json"
        data = json.loads(source.read_text())
        if "source" not in data and data.get("parent") == "../report.json":
            data["source"] = json.loads((folder.parent / "report.json").read_text())[
                "source"
            ]
        if (
            data.get("error")
            or not data.get("coverage")
            or data["size"] != size
            or Path(data["source"]).resolve() != target
            or data.get("sha256", sha) != sha
        ):
            raise ValueError(f"Invalid result or wrong photo: {folder}")
        for k in data["coverage"]:
            if not k.isidentifier() or k in report["coverage"]:
                raise ValueError(k)
            gray = folder / (k + ".png")
            alpha = folder / (k + "-alpha.png")
            with Image.open(gray) as m, Image.open(alpha) as a:
                if (
                    m.mode != "L"
                    or a.mode != "RGBA"
                    or list(m.size) != size
                    or m.size != a.size
                    or m.getextrema()[0] == m.getextrema()[1]
                    or not np.array_equal(np.asarray(m), np.asarray(a.getchannel("A")))
                ):
                    raise ValueError(gray)
                report["coverage"][k] = float(np.asarray(m).mean() / 255)
            report["reports"][k] = str(source.resolve())
            files.extend([gray, alpha])
    out.mkdir(parents=True)
    for f in files:
        shutil.copyfile(f, out / f.name)
    (out / "masks.json").write_text(json.dumps(report, indent=2))
    return report


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("target", type=Path)
    cli.add_argument("output", type=Path)
    cli.add_argument("folders", type=Path, nargs="+")
    a = cli.parse_args()
    print(pack(a.target, a.output, a.folders)["coverage"])
