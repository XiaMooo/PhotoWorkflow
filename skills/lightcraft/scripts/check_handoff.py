"""Read-only checks for the default SpektraLab to LightCraft handoff."""
import argparse
import json
from pathlib import Path
import subprocess
import sys


def check_optics(data, stage=None):
    if not isinstance(data, dict) or data.get("ok") is False:
        raise ValueError("LightCraft 设置读取失败")
    obj = data.get("result", data)
    if not isinstance(obj, dict):
        raise ValueError("缺少 result 对象")
    optics = obj.get("optics", obj)
    if not isinstance(optics, dict):
        raise ValueError("缺少 optics 对象")
    fields = {"lens_profile": stage == "lightcraft", "remove_ca": False, "distortion": 0,
              "vignetting": 0, "ca_red": 0, "ca_blue": 0,
              "defringe_green_amount": 0, "defringe_purple_amount": 0}
    issues = [] if stage else ["缺少 --lens-stage，无法判定校正环节"]
    for key, expected in fields.items():
        value = optics.get(key)
        valid = value is expected if isinstance(expected, bool) else (
            type(value) in (int, float) and value == 0)
        if not valid:
            issues.append(f"复核 optics.{key} = {value!r}，默认期望 {expected}")
    return issues


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tiff", type=Path)
    parser.add_argument("--optics", type=Path)
    parser.add_argument("--lens-stage", choices=["spektralab","lightcraft","off"])
    args = parser.parse_args()
    tags = ["FileType", "ImageSize", "BitsPerSample", "SamplesPerPixel",
            "PhotometricInterpretation", "Compression", "ICC_Profile:ProfileDescription",
            "LensModel"]
    result = subprocess.run(["exiftool", "-j", *["-" + tag for tag in tags],
                             str(args.tiff.resolve(strict=True))],
                            check=True, capture_output=True, text=True)
    meta = json.loads(result.stdout)[0]
    expected = {"FileType": ["TIFF"], "SamplesPerPixel": [3],
                "BitsPerSample": ["16 16 16"], "PhotometricInterpretation": ["RGB"],
                "Compression": ["Uncompressed", "LZW", "Adobe Deflate", "Deflate", "PackBits"],
                "ProfileDescription": ["ProPhoto RGB (ROMM)", "ProPhoto RGB", "ROMM RGB"]}
    issues = [f"复核 {key} = {meta.get(key)!r}" for key, allowed in expected.items()
              if meta.get(key) not in allowed]
    if not meta.get("ImageSize"):
        issues.append("尺寸未知")
    if args.optics:
        issues.extend(check_optics(json.loads(args.optics.read_text(encoding="utf-8")), args.lens_stage))
    print(json.dumps({"metadata": meta, "optics_input": str(args.optics) if args.optics else None,
                      "expected_lens_stage": args.lens_stage, "review": issues}, ensure_ascii=False))
    return int(bool(issues))


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, ValueError, IndexError, subprocess.CalledProcessError) as exc:
        print(f"无法完成检查 {exc}", file=sys.stderr)
        sys.exit(2)
