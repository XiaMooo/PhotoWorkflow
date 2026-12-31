#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
t=$(mktemp -d "$PWD/.native/smoke.XXXXXX")
echo "$t"
p=$HOME/.local/bin/photomasks
r=$HOME/.local/bin/rawclassic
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
$r "$raw" nc --dr 100 --ev 0.67 -o "$t/nc"
$r "$raw" cc --dr 200 --no-lens -o "$t/cc"
for k in nc cc; do
  if [[ $k == nc ]]; then dr=100; lens=lightcraft; else dr=200; lens=off; fi
  jq -e --argjson dr "$dr" '.dr == $dr' "$t/$k/RawClassic-$k/handoff.json"
  for master in "$t/$k"/masters/*.tif; do
    "$HOME/.local/bin/photo-handoff" check "$master" | jq -e '.metadata.ImageSize == "7028x4688" and (.review|length)==0'
    hash=$(sha256sum "$master" | cut -d' ' -f1)
    jq -e --arg stage "$lens" --arg hash "$hash" '.stage==$stage and .sha256==$hash' "$t/$k/${master##*/}.lens.json"
    if [[ $k == nc ]]; then
      ref=(PhotoMasks/experiments/backend-v3/rawtest/masters/*.tif)
      pixels() { magick "$1" -depth 16 rgb:- | sha256sum; }
      expected=$(pixels "${ref[0]}")
      actual=$(pixels "$master")
      test "$actual" = "$expected"
    fi
  done
done
echo "PASS masters, pixels, lens stages"
