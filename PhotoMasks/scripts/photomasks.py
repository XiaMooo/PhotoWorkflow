"""PhotoMasks CLI. Editor imports always attach to a visible session."""

import sys
import runpy
import os
import json
import hashlib
from pathlib import Path

base = Path(__file__).resolve().parent
data = Path(os.environ.get("C1_MODELS", base.parent / "AIModels"))
if getattr(sys, "frozen", False):
    base = Path(sys._MEIPASS) / "scripts"
    data = Path(
        os.environ.get("C1_MODELS", Path(sys.executable).resolve().parent / "AIModels")
    )
    os.environ["C1_MODELS"] = str(data.resolve())
    os.environ["LD_LIBRARY_PATH"] = os.environ.get("LD_LIBRARY_PATH_ORIG", "")
sys.path.insert(0, str(base))
cmds = {
    "mask": "masks",
    "face": "detail",
    "point": "detail",
    "pack": "pack_masks",
    "rank": "study",
    "import-lc": "batch_lc",
    "import-pc": "batch_pc",
    "_layer": "add_mask",
    "calibrate": "calibrate_pairs",
}


def main():
    if len(sys.argv) < 2 or sys.argv[1] in ("--help", "-h"):
        print("""photomasks 1.0 | local inference on aligned sRGB previews
  mask IMAGE NEW_DIR PART... [--backend ort|opencv] [--feather 1.25]
  face IMAGE NEW_DIR [--index N] [--parse]
  point IMAGE NEW_DIR --point X Y 1 [--point X Y 0 ...] | --interactive
  pack IMAGE NEW_DIR MASK_DIR...
  rank IMAGE NEW_DIR --compare PHOTO...
  calibrate NEW_DIR IMAGE...       experimental paired response
  import-lc IMAGE MASK_DIR BACKUP.json PART...
  import-pc IMAGE REVISION MASK_DIR PART...
  verify                         verify local weights
Use COMMAND --help for details. No editor changes except explicit import commands.""")
        return
    name = sys.argv.pop(1)
    if name == "verify":
        rows = json.loads((base.parent / "manifest.json").read_text())
        for row in rows:
            with (data / row["path"]).open("rb") as f:
                if hashlib.file_digest(f, "sha256").hexdigest() != row["sha256"]:
                    raise ValueError(row["path"])
        print(json.dumps({"verified": len(rows), "root": str(data)}))
        return
    if name not in cmds:
        raise ValueError("Unknown command. Run photomasks --help")
    if name == "rank" and not set(sys.argv[1:]) & {"--compare", "-h", "--help"}:
        raise ValueError("rank requires --compare")
    if name in ("face", "point"):
        sys.argv.insert(1, name)
    runpy.run_path(str(base / (cmds[name] + ".py")), run_name="__main__")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, RuntimeError) as error:
        sys.exit(str(error))
