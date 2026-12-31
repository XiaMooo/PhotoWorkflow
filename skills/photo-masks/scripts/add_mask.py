"""Import one aligned alpha PNG into the active PhotoCraft document."""

from pathlib import Path
import argparse
import json
from PIL import Image
import pc

p = argparse.ArgumentParser()
p.add_argument("target", type=Path)
p.add_argument("revision", type=int)
p.add_argument("alpha", type=Path)
p.add_argument("label")
args = p.parse_args()


def check(ok, why):
    if not ok:
        raise RuntimeError(why)


def read(tool, **kw):
    return json.loads(pc.call(tool, **kw)[0]["text"])


def active(revision):
    doc = read("doc_inspect")
    check(
        doc["path"] == str(args.target.resolve()) and doc["revision"] == revision,
        "target changed",
    )
    return doc


def session():
    return read("session_list")["session"]


pc.connect()
s = session()
doc = active(args.revision)
check(
    not doc["hasSelection"] and not doc.get("quickMask"),
    "existing selection or quick mask",
)
check(not any(x["name"] == args.label for x in doc["layers"]), "duplicate layer")
path = str(args.alpha.resolve())
check(all(x["path"] != path for x in s["documents"]), "mask already open")
with Image.open(path) as im:
    check(
        im.format == "PNG"
        and "A" in im.getbands()
        and im.size == (doc["width"], doc["height"]),
        "expected full canvas RGBA PNG",
    )
    alpha = im.getchannel("A")
    check(alpha.getextrema()[0] != alpha.getextrema()[1], "constant alpha")
    left, t, r, b = alpha.getbbox()
read("doc_open", path=path)
after = session()
idx = after["active"]


def fresh(s):
    return any(
        d["index"] == idx
        and d["path"] == path
        and not d["dirty"]
        and d["revision"] == 1
        for d in s["documents"]
    )


check(
    fresh(after) and len(after["documents"]) == len(s["documents"]) + 1,
    "unexpected mask document",
)
read("doc_select", index=s["active"])
active(args.revision)
check(fresh(session()), "mask changed")
read(
    "command_run",
    id="select.loadSelection",
    params=dict(channel="transparency", document=idx),
)
sel = active(args.revision + 1)
check(
    sel["hasSelection"] and sel["selectionBounds"] == [left, t, r - left, b - t],
    "selection differs from alpha, inspect before continuing",
)
result = read(
    "command_run",
    id="layer.newAdjustmentLayer.exposure",
    params=dict(name=args.label, exposure=0),
)
target = active(args.revision + 2)
check(
    any(
        x["id"] == result["layer"] and x["hasMask"] and x["kind"] == "Adjustment"
        for x in target["layers"]
    ),
    "layer mask not verified",
)
if fresh(session()):
    read("doc_close", index=idx)
print(
    json.dumps(
        dict(
            path=target["path"],
            revision=target["revision"],
            layer=result["layer"],
            bounds=sel["selectionBounds"],
        )
    )
)
