"""Exercise native packaging and both editor protocols without private assets."""

import hashlib
import json
import subprocess
import sys
import tempfile
from pathlib import Path
from PIL import Image, ImageDraw

stage = Path(".native/stage")
pm = stage / "photomasks/photomasks"
raw = stage / "rawclassic/rawclassic"
guide = (pm.parent / "AIModels/README.md").read_text()
for row in json.loads((pm.parent / "manifest.json").read_text()):
    assert f"`{row['path']}`" in guide, row["path"]
for exe in [pm, raw]:
    subprocess.run([exe, "--help"], check=True)
    libs = subprocess.check_output(["ldd", exe], text=True)
    assert "not found" not in libs and "libpython" not in libs
with tempfile.TemporaryDirectory() as tmp:
    d = Path(tmp)
    root = d / "missing"
    status = json.loads(subprocess.check_output([pm, "verify", "--root", root]))
    assert status["verified"] == 0 and status["available"] == []
    assert len(status["missing"]) == status["total"] > 0
    missing = subprocess.run(
        [pm, "verify", "--all", "--root", root], capture_output=True, text=True
    )
    assert (
        missing.returncode
        and "C1_MODELS" in missing.stderr
        and "Capture One" in missing.stderr
    )
    photo = d / "test.png"
    size = (2400, 3598)
    Image.new("RGB", size, "gray").save(photo)
    for command, model in [
        (["mask", photo, d / "out", "skin"], "skinMasking"),
        (["face", photo, d / "out"], "faceMesh"),
        (["point", photo, d / "out", "--point", "40", "50", "1"], "eSamDecoder"),
        (["rank", photo, d / "out", "--compare", photo], "similarity"),
        (["calibrate", d / "out", photo, photo, photo], "autoRotation"),
    ]:
        result = subprocess.run(
            [pm, *command, "--root", root], capture_output=True, text=True
        )
        assert result.returncode == 1 and model in result.stderr, result.stderr
        assert not (d / "out").exists()
    broken = "Common/PeopleMasking/skinMasking.onnx"
    (root / broken).parent.mkdir(parents=True)
    (root / broken).write_bytes(b"invalid")
    result = subprocess.run([pm, "verify", "--root", root], capture_output=True)
    assert result.returncode == 1 and broken in json.loads(result.stdout)["invalid"]
    report = dict(
        source=str(photo.resolve()),
        size=size,
        coverage={},
        sha256=hashlib.sha256(photo.read_bytes()).hexdigest(),
    )
    for k, bbox in [("eyes", (200, 300, 500, 365)), ("skin", (150, 200, 800, 970))]:
        m = Image.new("L", size)
        ImageDraw.Draw(m).ellipse(bbox, fill=255)
        m.save(d / f"{k}.png")
        a = Image.new("RGBA", size, "white")
        a.putalpha(m)
        a.save(d / f"{k}-alpha.png")
        report["coverage"][k] = 0.1
    (d / "masks.json").write_text(json.dumps(report))
    packed = d / "packed"
    cmd = [pm, "pack", photo, packed, d]
    subprocess.run(cmd, check=True)
    assert subprocess.run(cmd).returncode != 0
    subprocess.run([sys.executable, "native/test-bridge.py", pm, packed], check=True)
    report["sha256"] = "corrupted"
    (d / "masks.json").write_text(json.dumps(report))
    assert subprocess.run([pm, "pack", photo, d / "bad", d]).returncode != 0
    assert not (d / "bad").exists()
    for opts in (
        [],
        ["--dr"],
        ["--dr", "auto"],
        ["--dr=50"],
        ["--dr=200", "--dr", "400"],
        ["--dr="],
    ):
        result = subprocess.run(
            [raw, photo, "nc", "-o", d / "invalid", *opts],
            capture_output=True,
            text=True,
        )
        assert (
            result.returncode
            and "--dr" in result.stderr
            and not (d / "invalid").exists()
        )
    for value in ("100", "200", "400"):
        # Check option parsing before filesystem access without private RAW data.
        result = subprocess.run(
            [raw, d / "absent.ARW", "cc", "-o", d / "invalid", "--dr", value],
            capture_output=True,
            text=True,
        )
        assert (
            result.returncode
            and "absent.ARW" in result.stderr
            and not (d / "invalid").exists()
        )
    assert (
        subprocess.run(
            [raw, photo, "nc", "-o", d / "invalid", "--dr", "100", "--ev", "nan"]
        ).returncode
        != 0
    )
    assert not (d / "invalid").exists()
