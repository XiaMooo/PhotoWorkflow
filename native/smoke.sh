#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
t=$(mktemp -d "$PWD/.native/smoke.XXXXXX")
echo "$t"
p=.native/stage/photomasks/photomasks
r=.native/stage/rawclassic/rawclassic
f=PhotoMasks/fixtures/neutral.jpg
raw=RawClassic/samples/DSC00593.ARW
reject() { if "$@"; then
  echo "unexpected success $*" >&2; exit 1
fi; }
$p verify --all
$p mask $f "$t/basic" face skin body hair clothes person subject background
people=Common/PeopleMasking
mkdir -p "$t/subset/$people"
ln -s "$PWD/PhotoMasks/AIModels/$people/skinMasking.onnx" "$t/subset/$people/"
$p verify --root "$t/subset"
code=0
$p mask $f "$t/mixed" subject skin --root "$t/subset" || code=$?
test "$code" = 2
cmp "$t/basic/skin.png" "$t/mixed/skin.png"
test ! -e "$t/mixed/subject.png"
grep -q subjectMasking "$t/mixed/masks.json"
$p mask $f "$t/dnn" skin subject --backend=opencv
$p mask $f "$t/small" skin --size 1200 1799 --feather 0
$p face $f "$t/face" --parse
$p point $f "$t/point" --point 1100 1400 1 --point 1100 3000 0
$p pack $f "$t/pack" "$t/basic" "$t/face" "$t/point"
printf '[]\n[[1100,1400,1],[1100,3000,0]]\n' | $p point $f "$t/interactive" --interactive
cmp "$t/point/selection.png" "$t/interactive/round-002/selection.png"
$p rank $f "$t/rank" --compare $f RawClassic/sunlight/{10,22}/neutral.jpg
$p calibrate "$t/calibrate" $f RawClassic/sunlight/{10,22}/neutral.jpg
reject $p mask $f "$t/basic" skin
reject $p mask $f "$t/wrong" skin --size 100 100
reject $p pack $f "$t/duplicate" "$t/face" "$t/face"
reject $r "$raw" cc --dr 100 --ev nan -o "$t/bad"
reject $r "$raw" cc --dr 100 -o "$t"
PhotoMasks/.venv/bin/python native/test-bridge.py "$p" "$t/pack"
$r "$raw" nc --dr 100 --ev 0.67 -o "$t/nc"
$r "$raw" cc --dr 200 --no-lens -o "$t/cc"
RawClassic/.models/bin/python - "$t" <<'PY'
import sys,hashlib,json,tifffile,numpy as np
from pathlib import Path
t=Path(sys.argv[1])
for k,stage in [('nc','lightcraft'),('cc','off')]:
    handoff=json.loads((t/k/f'RawClassic-{k}/handoff.json').read_text())
    assert handoff['dr']==(100 if k=='nc' else 200)
    f=next((t/k/'masters').glob('*.tif'))
    with f.open('rb') as stream:
        assert json.loads((t/k/(f.name+'.lens.json')).read_text())==dict(stage=stage,sha256=hashlib.file_digest(stream,'sha256').hexdigest())
    img=tifffile.imread(f)
    assert img.dtype==np.uint16 and img.shape==(4688,7028,3)
    if k=='nc':
        ref=next(Path('PhotoMasks/experiments/backend-v3/rawtest/masters').glob('*.tif'))
        assert np.array_equal(img,tifffile.imread(ref))
print('PASS masters, pixels, lens stages')
PY
