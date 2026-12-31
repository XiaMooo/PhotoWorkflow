"""Render a fresh RawClassic master with optical EXIF and no lens processing."""

from pathlib import Path
import argparse
import subprocess
import json
import sys

p = argparse.ArgumentParser()
p.add_argument("source", type=Path)
p.add_argument("style", choices=["nc", "cc"])
p.add_argument("--dr", required=True, choices=["100", "200", "400"], action="append")
p.add_argument("--ev", type=float, default=0)
p.add_argument("--no-lens", action="store_true")
a = p.parse_args()
if len(a.dr) != 1:
    p.error("Specify --dr only once")
dr = a.dr[0]
r = a.source.resolve(strict=True)
d = r.parent.parent
if r.parent.name != "source":
    p.error("Expected JOB/source/RAW")
dest = d / "masters" / (r.stem + "-RawClassic-" + a.style.upper() + ".tif")
dest.parent.mkdir(exist_ok=True)
if dest.exists():
    raise FileExistsError(dest)
out = d / ("RawClassic-" + a.style)
subprocess.run(
    ["precurve/study", r, out, str(a.ev), a.style, dr],
    cwd=Path(sys._MEIPASS)
    if getattr(sys, "frozen", False)
    else Path(__file__).resolve().parents[1],
    check=True,
    stdout=sys.stderr,
)
t = out / (a.style + "-s4.tif")
tags = [
    "Make",
    "Model",
    "LensModel",
    "LensMake",
    "FocalLength",
    "FNumber",
    "ExposureTime",
    "ISO",
    "DateTimeOriginal",
]
subprocess.run(
    ["exiftool", "-o", dest, "-TagsFromFile", r, *["-EXIF:" + k for k in tags], t],
    check=True,
    stdout=sys.stderr,
)


def meta(f):
    return json.loads(
        subprocess.check_output(
            ["exiftool", "-j", "-n", *["-EXIF:" + k for k in tags], f]
        )
    )[0]


src = meta(r)
m = meta(dest)
for k in ["Make", "Model", "LensModel", "FocalLength", "FNumber"]:
    if src.get(k) != m.get(k):
        raise ValueError(k)
(out / "handoff.json").write_text(
    json.dumps(
        dict(
            raw=str(r),
            style=a.style,
            dr=int(dr),
            ev=a.ev,
            lensCorrection=False,
            metadata=m,
        ),
        indent=2,
    )
)
from lens import record

record(dest, "off" if a.no_lens else "lightcraft")
print(m)
