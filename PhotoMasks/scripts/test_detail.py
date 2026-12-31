"""Unit checks plus an optional verification of local fixture artifacts."""

import json
import os
import unittest
from pathlib import Path
import numpy as np
from PIL import Image
from detail import frame, decode, select
from local_onnx import MODELS
from study import peak


class Geometry(unittest.TestCase):
    def test_frame(self):
        eyes = np.array([[1, 8], [9, 2]])
        m = frame(eyes.mean(0), 20, eyes, 100)
        np.testing.assert_allclose(np.array([[25, 50, 1], [75, 50, 1]]) @ m.T, eyes)

    def test_point_limits(self):
        for pts in [[], [(1, 1, 0)], [(3, 1, 1)], [(0, 0, 1)] * 7, [(1, 1, 2)]]:
            with self.assertRaises(ValueError):
                decode(None, None, (3, 2), pts)

    def test_prompt(self):
        def model(feed):
            np.testing.assert_array_equal(feed["orig_im_size"], [20, 30])
            np.testing.assert_array_equal(feed["point_coords"][0, 0, 0], [21, 12])
            self.assertTrue((feed["point_labels"][0, 0, 1:] == -1).all())
            return np.zeros((1, 1, 3, 256, 256)), np.zeros((1, 1, 3))

        decode(model, None, (30, 20), [(21, 12, 1)])

    def test_reject(self):
        y = np.ones((3, 2, 2), "f")
        points = [(0, 0, 1), (1, 1, 0)]
        self.assertIsNone(select(y, [1, 2, 3], (2, 2), points)[0])
        y[0, 1, 1] = -1
        self.assertEqual(select(y, [1, 2, 3], (2, 2), points)[0], 0)

    def test_grid(self):
        y = np.zeros((3549, 6), "f")
        y[2704 + 27] = [0.5, 0.5, 0, 0, 1, 1]
        self.assertEqual(peak(y, (416, 208))["center"], [24, 12])


@unittest.skipUnless(
    os.getenv("PHOTO_REPORTS"), "set PHOTO_REPORTS to the experiment directory"
)
class Fixture(unittest.TestCase):
    def test_local(self):
        root = Path(os.environ["PHOTO_REPORTS"])
        models = set()
        for folder, parts in [
            ("final-face", ["eyes", "lips"]),
            ("point", ["selection"]),
            ("final-study", []),
        ]:
            path = root / folder
            data = json.loads((path / "report.json").read_text())
            models.update(data["models"])
            for key in parts:
                with (
                    Image.open(path / f"{key}.png") as m,
                    Image.open(path / f"{key}-alpha.png") as a,
                ):
                    self.assertEqual(m.size, (2400, 3598))
                    np.testing.assert_array_equal(np.asarray(m), np.asarray(a)[:, :, 3])
                    self.assertEqual(m.getextrema(), (0, 255))
            if folder == "final-face":
                self.assertEqual(len(data["mesh_xy"]), 478)
                self.assertEqual(sum(data["parser_counts"]), 513**2)
                self.assertEqual(len(data["faces"]), 1)
            if folder == "point":
                self.assertEqual(data["valid"], [True, False, False])
                self.assertEqual(data["selected"], 0)
            if folder == "final-study":
                self.assertGreater(data["iou"], 0.98)
                self.assertEqual(data["counts"]["pair"], 2)
                self.assertEqual(data["counts"]["blank"], 0)
                for key in ("dust", "beautyMarks"):
                    for x, y in [(139, 139), (70, 91), (180, 203)]:
                        self.assertLess(
                            np.linalg.norm(
                                np.array(data[key][f"rgb255-{x}-{y}"]["center"])
                                - [x, y]
                            ),
                            2,
                        )
        self.assertEqual(models, set(MODELS))


if __name__ == "__main__":
    unittest.main()
