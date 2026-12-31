from bridge import Bridge, Path, json, sys, subprocess
import time, lens

d = Path(sys.argv[1]).resolve(strict=True)
files = sorted((d / "masters").glob("*.tif"))
triplet = len(files) == 3 and all(
    any("-Scan-" + style + "-" in f.name for f in files)
    for style in ("frontier", "neutral", "noritsu")
)
if (
    not triplet
    and len(files) not in (1, 2)
    or len({f.name.split("-RawClassic-")[0].split("-SpektraLab-")[0] for f in files})
    != 1
):
    raise ValueError(files)
stem = files[0].name.split("-RawClassic-")[0].split("-SpektraLab-")[0]


def check(f, extra=[]):
    r = subprocess.run(
        [
            "python3",
            str(Path.home() / ".codex/skills/lightcraft/scripts/check_handoff.py"),
            str(f),
            *extra,
        ],
        capture_output=True,
        text=True,
    )
    o = json.loads(r.stdout)
    if o["review"] and o["review"] != [
        "复核 ProfileDescription = 'RawClassic ProPhoto RGB gamma 1.8'"
    ]:
        raise RuntimeError(o)
    return o


routes = {f: lens.route(f) for f in files}
for f in files:
    check(f)
b = Bridge("127.0.0.1:7980")
c = b.call
before = c("doc_inspect")["library"]["selection"]


def query():
    return {
        x["path"]: x
        for x in c("query_photos", filter=dict(text=stem), limit=500)["photos"]
    }


q = query()
new = [str(f) for f in files if str(f) not in q]
if new:
    if (d / "import.json").exists():
        raise RuntimeError("Check previous import")
    data = c("import", mode="add", paths=new)
    (d / "import.json").write_text(json.dumps(data))
    if data["failed"] or len(data["imported"]) != len(new):
        raise RuntimeError(data)
    q = query()
ids = []
for f in files:
    x = q[str(f)]
    i = x["id"]
    ids.append(i)
    dev = d / f"develop-{i}.json"
    before_dev = c("get_develop", id=i)
    stage = routes[f]
    if stage == "lightcraft" and not before_dev["optics"]["lens_profile"]:
        tags = json.loads(
            subprocess.check_output(
                [
                    "exiftool",
                    "-j",
                    "-Make",
                    "-Model",
                    "-LensModel",
                    "-FocalLength",
                    "-FNumber",
                    str(f),
                ]
            )
        )[0]
        if not all(
            tags.get(k)
            for k in ["Make", "Model", "LensModel", "FocalLength", "FNumber"]
        ):
            raise RuntimeError("Check incomplete lens EXIF")
        (d / f"before-lens-{i}.json").write_text(json.dumps(before_dev, indent=2))
    after = lens.apply(
        c, i, stage, str(f) in new and not x.get("edited", True), before_dev
    )
    dev.write_text(json.dumps(after, indent=2))
    report = check(f, ["--optics", str(dev), "--lens-stage", stage])
    print(i, x["fileName"], report["review"], flush=True)
    (d / f"check-{i}.json").write_text(json.dumps(report, ensure_ascii=False, indent=2))
s = c("doc_inspect")["library"]["selection"]
if s != before and s["active"] not in ids:
    raise RuntimeError("Selection changed")
if triplet:
    ids = [i for f, i in zip(files, ids) if "-Scan-neutral-" not in f.name]
c("select_photos", ids=ids, active=ids[0])
if c("doc_inspect")["library"]["selection"]["active"] != ids[0]:
    raise RuntimeError("Selection changed")
c("set_ui", state={"view": "compare" if len(ids) == 2 else "detail"})
time.sleep(3)
ui = c("ui_inspect")
print(ui["selection"], ui["ui"].get("view"), ui["activity"], ui["notices"][:2])
if set(ui["selection"]) != set(ids):
    raise RuntimeError("Check selection")
c("ui_screenshot", format="jpeg", maxSize=1000, save=d / "view.jpg")
