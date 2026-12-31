"""Add requested alpha masks to a confirmed PhotoCraft document."""

import argparse
import hashlib
import json
import subprocess
import sys
from pathlib import Path

p = argparse.ArgumentParser()
p.add_argument("target", type=Path)
p.add_argument("revision", type=int)
p.add_argument("folder", type=Path)
p.add_argument("parts", nargs="+")
a = p.parse_args()
r = json.loads((a.folder / "masks.json").read_text())
with a.target.open("rb") as fp:
    if r.get("sha256") and hashlib.file_digest(fp, "sha256").hexdigest() != r["sha256"]:
        p.error("Source file changed")
if Path(r["source"]).resolve() != a.target.resolve():
    p.error("Use add_mask.py for a separately verified aligned preview")
for key in a.parts:
    if key not in r["coverage"] or not 0 < r["coverage"][key] < 1:
        p.error("Missing or empty mask " + key)
rev = a.revision
for key in dict.fromkeys(a.parts):
    result = subprocess.check_output(
        [
            sys.executable,
            "_layer" if getattr(sys,"frozen",False) else Path(__file__).with_name("add_mask.py"),
            a.target,
            str(rev),
            a.folder / (key + "-alpha.png"),
            "ONNX " + key,
        ],
        text=True,
    )
    print(result.strip(), flush=True)
    rev = json.loads(result)["revision"]
