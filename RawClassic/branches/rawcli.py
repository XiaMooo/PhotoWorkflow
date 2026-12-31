"""Create a fresh RAW job and render a 16-bit ProPhoto master."""

from pathlib import Path
import argparse
import sys
import os
import shutil
import json
import runpy
import contextlib

p = argparse.ArgumentParser(prog="rawclassic", description=__doc__)
p.add_argument("raw", type=Path)
p.add_argument("style", choices=["cc", "nc"])
p.add_argument("-o", "--output", type=Path, required=True, help="new job directory")
p.add_argument("--dr", required=True, choices=["100", "200", "400"], action="append")
p.add_argument("--ev", type=float, default=0)
p.add_argument(
    "--no-lens", action="store_true", help="also skip downstream lens correction"
)
a = p.parse_args()
if len(a.dr) != 1:
    p.error("Specify --dr only once")
dr = a.dr[0]
if not -10 <= a.ev <= 10:
    p.error("EV must be in [-10,10]")
r = a.raw.resolve(strict=True)
if not r.is_file():
    p.error("Expected RAW file")
d = a.output.absolute()
if d.exists():
    p.error("Choose a new job directory")
if getattr(sys, "frozen", False):
    os.environ["LD_LIBRARY_PATH"] = os.environ.get("LD_LIBRARY_PATH_ORIG", "")
d.mkdir(parents=True)
(d / "source").mkdir()
target = d / "source" / r.name
shutil.copy2(r, target)
sys.argv = ["rawclassic", str(target), a.style, "--dr", dr, "--ev", str(a.ev)] + (
    ["--no-lens"] if a.no_lens else []
)
folder = Path(__file__).resolve().parent
sys.path.insert(0, str(folder))
with contextlib.redirect_stdout(sys.stderr):
    runpy.run_path(str(folder / "classic.py"), run_name="__main__")
print(
    json.dumps(
        {
            "job": str(d),
            "source": str(r),
            "master": str(next((d / "masters").glob("*.tif"))),
            "style": a.style,
            "dr": int(dr),
            "ev": a.ev,
            "lens_stage": "off" if a.no_lens else "lightcraft",
        }
    )
)
