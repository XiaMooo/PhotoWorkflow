"""Regression tests for handoff, prompt refusal, face rejection and calibration."""

import unittest
import json
import tempfile
from pathlib import Path
from PIL import Image
import numpy as np
from pack_masks import pack, digest
from calibrate_pairs import evaluate
from local_onnx import BASE
from batch_lc import brush


class Handoff(unittest.TestCase):
    def test_pack(self):
        folder = BASE / "experiments/scenes-v3/Collins/0"
        src = Path(json.loads((folder / "report.json").read_text())["source"])
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            report = pack(src, root / "ok", [folder])
            self.assertEqual(report["sha256"], digest(src))
            self.assertEqual(set(report["coverage"]), {"eyes", "lips"})
            self.assertRaises(ValueError, pack, src, root / "dup", [folder, folder])
            self.assertRaises(
                ValueError, pack, BASE / "fixtures/neutral.jpg", root / "bad", [folder]
            )
            for name in report["coverage"]:
                mask = root / "ok" / (name + ".png")
                strokes = brush(mask, report["size"])["strokes"]
                self.assertTrue(strokes)
                with Image.open(mask) as img:
                    y, x = np.where(np.asarray(img) > 127)
                    self.assertEqual(
                        sum(
                            round(
                                (s["points"][1]["x"] - s["points"][0]["x"]) * img.width
                            )
                            + 1
                            for s in strokes
                        ),
                        len(x),
                    )

    def test_gate(self):
        base = BASE / "experiments/scenes-v3"
        rows = json.loads((base / "report.json").read_text())["scenes"]
        self.assertEqual(len(rows), 31)
        self.assertEqual(sum(len(x["accepted"]) for x in rows), 4)
        bad = base / "DSC00593/0"
        self.assertFalse((bad / "eyes.png").exists())
        self.assertGreater(
            json.loads((bad / "report.json").read_text())["eye_error_fraction"], 0.20
        )

    def test_retry(self):
        base = BASE / "experiments/clothes-v2"
        for i, ok in enumerate([False, True, False], 1):
            folder = base / f"round-{i:03}"
            report = json.loads((folder / "report.json").read_text())
            self.assertEqual((folder / "selection.png").exists(), ok)
            if ok:
                with Image.open(folder / "selection.png") as im:
                    for x, y, label in report["points"]:
                        self.assertEqual(im.getpixel((x, y)), label * 255)

    def test_held_out(self):
        report = json.loads(
            (BASE / "experiments/calibration-v2/report.json").read_text()
        )
        self.assertEqual(len(report["samples"]), 29)
        for k, scale in [("exposure", 1), ("rotation", 10)]:
            r = evaluate([s[k] for s in report["samples"]], scale)
            self.assertAlmostEqual(r["mae"], report[k]["mae"])
            self.assertLess(r["mae"], r["baseline"])


if __name__ == "__main__":
    unittest.main()
