from bridge import Bridge, Path, json, sys
import argparse, time
from lens import record

parser = argparse.ArgumentParser()
parser.add_argument("source", type=Path)
parser.add_argument("--no-lens", action="store_true")
parser.add_argument("--scan", nargs="+", choices=["neutral", "frontier", "noritsu"])
parser.add_argument("--strength", type=int, default=100)
a = parser.parse_args()
if not 0 <= a.strength <= 100 or (a.strength != 100 and not a.scan):
    parser.error("Use --scan with a strength of 0 to 100")
r = a.source.resolve(strict=True)
d = r.parent.parent
out = d / "SpektraLab"
b = Bridge("sp")


def read(n, **kw):
    o = b.call(n, path=str(r), **kw)
    (d / (n + ".json")).write_text(json.dumps(o, indent=2))
    return o


def check():
    a = b.call("get_active")
    if a["path"] != str(r) or a["unsaved"] or a["conflict"]:
        raise RuntimeError(a)
    return b.call("get_edit", path=str(r))


e = check()
h = read("get_history")
if h["undo"] or h["redo"]:
    raise RuntimeError("Use a fresh working copy")
lc = read("describe_image")["metadata"].get("lens_correction") or {}
off = a.no_lens
enable = not off and bool(lc.get("available") and lc.get("profile"))
p = e["params"]
if (
    p.get("rgbScan")
    or p["digitalIntermediate"]
    or p["scanFilm"]
    or not p["grainActive"]
    or p["filmStock"] != "kodak_portra_400"
    or p["printStock"] != "kodak_supra_endura"
    or p["exposureCompensationEV"] != 0
):
    raise RuntimeError("Review film defaults")
out.mkdir()
read("create_checkpoint", label="Raw branches: normal development")
if check() != e:
    raise RuntimeError("Edit changed")
if e["decode"]["lensCorrection"] != enable:
    if e["decode"]["lensCorrection"] and not off:
        raise RuntimeError("Check existing lens match")
    b.call(
        "edit_image",
        path=str(r),
        patch={"decode": {"lensCorrection": enable}},
        preview=True,
    )
    time.sleep(4)
    e = check()
    if e["decode"]["lensCorrection"] != enable:
        raise RuntimeError("Lens setting changed")
for look in dict.fromkeys(a.scan or ["paper"]):
    if check() != e:
        raise RuntimeError("Edit changed")
    folder = out / look if a.scan else out
    if a.scan:
        folder.mkdir()
        patch = dict(rgbScan=True, scanStyle=look, scanStrength=a.strength)
        if "classicStyle" in p:
            patch["classicStyle"] = "off"
        expected = {**e["params"], **patch}
        b.call("edit_image", path=str(r), patch=dict(params=patch), preview=True)
        time.sleep(4)
        previous = e
        e = check()
        if e["params"] != expected or e["decode"] != previous["decode"]:
            raise RuntimeError(
                "Check scan settings "
                + str([k for k in expected if expected[k] != e["params"].get(k)])
            )
    name = "film" if not a.scan else look
    b.call(
        "preview_image", path=str(r), long_edge=1400, save=d / (name + "-preview.jpg")
    )
    if check() != e:
        raise RuntimeError("Edit changed")
    (d / (name + "-edit.json")).write_text(json.dumps(e, indent=2))
    o = b.call(
        "export_image", path=str(r), folder=str(folder), recipe="TIFF 16-bit — ProPhoto"
    )
    if check() != e:
        raise RuntimeError("Edit changed during export")
    (f,) = map(Path, o["files"])
    if f.parent != folder or f.suffix.lower() not in (".tiff", ".tif"):
        raise RuntimeError(o)
    suffix = f"-Scan-{look}-{a.strength}" if a.scan else ""
    dest = d / "masters" / (r.stem + "-SpektraLab-Portra400" + suffix + ".tif")
    if dest.exists():
        raise FileExistsError(dest)
    f.rename(dest)
    record(dest, "off" if off else "spektralab" if enable else "lightcraft")
    (d / (name + "-export.json")).write_text(
        json.dumps(dict(master=str(dest), export=o), indent=2)
    )
    print(dest, flush=True)
