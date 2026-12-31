#!/usr/bin/env python3
"""Offline protocol test. Never connects to a desktop."""

import base64, json, os, subprocess, sys, tempfile, zlib
from pathlib import Path


def serve(lc):
    image = os.environ["TEST_IMAGE"]
    docs = [dict(index=0, path=image, dirty=True, revision=1)]
    doc = dict(
        path=image, revision=1, width=2400, height=3598, layers=[], hasSelection=False
    )
    develop = dict(
        crop=dict(
            flip_h=False,
            flip_v=False,
            geometry=dict(angle=0, rect=dict(x0=0, y0=0, x1=1, y1=1)),
        ),
        geometry=dict(
            scale=100,
            upright="off",
            upright_transform=None,
            horizontal=0,
            vertical=0,
            rotate=0,
            aspect=0,
            offset_x=0,
            offset_y=0,
        ),
        orientation="Normal",
        optics=dict(lens_profile=False, distortion=0),
        masks=[dict(id=2, name="original")],
    )
    reads = 0
    for line in sys.stdin:
        req = json.loads(line)
        if "id" not in req:
            continue
        result = {}
        if req["method"] == "tools/call":
            tool = req["params"]["name"]
            a = req["params"]["arguments"]
            item = {}
            if tool == "doc_inspect":
                item = (
                    dict(library=dict(selection=dict(ids=[5], active=5))) if lc else doc
                )
            elif tool == "query_photos":
                item = dict(photos=[dict(id=5, path=image, width=2400, height=3598)])
            elif tool == "get_develop":
                reads += 1
                if reads == 2 and os.getenv("TEST_CONFLICT"):
                    develop["changed"] = True
                item = develop
            elif tool == "set_develop":
                assert not os.getenv("TEST_CONFLICT")
                develop.update(a["settings"])
                for mask in develop["masks"][1:]:
                    shape = mask["components"][0]["shape"]
                    if shape["kind"] == "brush":
                        assert shape["strokes"]
                    else:
                        seg = shape["seg"]
                        q = zlib.decompress(base64.b64decode(seg["data"]), -15)
                        assert (
                            seg["side"] == 1024
                            and len(q) == 1024**2
                            and len(set(q)) > 1
                        )
            elif tool == "session_list":
                item = dict(session=dict(active=len(docs) - 1, documents=docs))
            elif tool == "doc_open":
                docs.append(dict(index=1, path=a["path"], dirty=False, revision=1))
            elif tool == "doc_close":
                docs.pop()
            elif tool == "doc_select":
                assert a["index"] == 0
            elif tool == "command_run":
                doc["revision"] += 1
                if a["id"] == "select.loadSelection":
                    doc.update(
                        hasSelection=True,
                        selectionBounds=json.loads(os.environ["TEST_BOUNDS"]),
                    )
                else:
                    doc["layers"].append(
                        dict(
                            name=a["params"]["name"],
                            id=8,
                            kind="Adjustment",
                            hasMask=True,
                        )
                    )
                    item = {"layer": 8}
            else:
                raise ValueError(tool)
            result = {"content": [dict(type="text", text=json.dumps(item))]}
        print(json.dumps(dict(jsonrpc="2.0", id=req["id"], result=result)), flush=True)


def test():
    from PIL import Image

    cli = Path(sys.argv[1]).resolve()
    masks = Path(sys.argv[2]).resolve()
    f = json.loads((masks / "masks.json").read_text())["source"]
    x, y, r, b = Image.open(masks / "eyes-alpha.png").getchannel("A").getbbox()
    with tempfile.TemporaryDirectory() as d:
        # Use a closed PATH to prevent accidental invocation of a real editor.
        for name, target in [
            ("python3", sys.executable),
            ("lightcraft-cli", __file__),
            ("photocraft-cli", __file__),
        ]:
            (Path(d) / name).symlink_to(Path(target).absolute())
        env = dict(
            PATH=d,
            TEST_IMAGE=f,
            TEST_BOUNDS=json.dumps([x, y, r - x, b - y]),
            PC_TOKEN="unused",
        )
        for i in range(3):
            backup = Path(d) / str(i)
            p = subprocess.run(
                [cli, "import-lc", f, masks, backup, "eyes", "skin"]
                + (["--brush"] if i == 1 else []),
                env=env | ({"TEST_CONFLICT": "yes"} if i == 2 else {}),
                capture_output=True,
                text=True,
                timeout=20,
            )
            assert json.loads(backup.read_text())["develop"]["masks"] == [
                dict(id=2, name="original")
            ]
            if i == 2:
                assert p.returncode and "Edits changed" in p.stderr, p
            else:
                assert p.returncode == 0 and "ONNX eyes" in p.stdout, p
        p = subprocess.check_output(
            [cli, "import-pc", f, "1", masks, "eyes"], env=env, timeout=20
        )
        assert json.loads(p)["revision"] == 3
        print("PASS SegMask, brush, edit conflict, PhotoCraft alpha")


if Path(sys.argv[0]).name.endswith("-cli"):
    serve(Path(sys.argv[0]).name == "lightcraft-cli")
else:
    test()
