#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$(realpath "$0")")"
root=$PWD
dest="$HOME/.local/opt/photo-workflow-cli"
for name in photomasks rawclassic; do
  link="$HOME/.local/bin/$name"
  if [[ -e "$link" || -L "$link" ]]; then
    [[ $(readlink "$link" || true) == "$dest/$name/$name" ]] || {
      echo "occupied: $link" >&2; exit 1
    }
  fi
done
if [[ -e "$dest" ]]; then
  [[ -x "$dest/rawclassic/rawclassic" && -x "$dest/photomasks/photomasks" && ! -L "$dest" ]] || exit 2
fi
if [[ ${SYSTEM_DEPS:-0} == 1 ]]; then
  dep=/usr
else
  bash native/deps.sh
  dep="$root/.native/deps/usr"
fi
work="$root/.native/stage"
r="$work/rawclassic"
p="$work/photomasks"
mkdir -p "$r" "$p" "$work/licenses" "$work/PhotoMasks"
cp LICENSE THIRD_PARTY_NOTICES.md "$work/"
cp PhotoMasks/MODELS.md PhotoMasks/manifest.json "$work/PhotoMasks/"
cp "$dep/share/licenses/nlohmann-json/LICENSE.MIT" "$work/licenses/nlohmann-json.txt"
cp "$dep/share/licenses/onnxruntime-cpu/LICENSE" "$work/licenses/onnxruntime.txt"
cp "$dep/share/licenses/onnxruntime-cpu/ThirdPartyNotices.txt" "$work/licenses/onnxruntime-third-party.txt"
ln -sfn "$root/RawClassic/stages" "$r/stages"
ln -sfn "$root/PhotoMasks/AIModels" "$p/AIModels"
cp PhotoMasks/manifest.json "$p/"
if [[ "$dep" != /usr ]]; then
  cp -a "$dep"/lib/libonnxruntime*.so* "$p/"
else
  rm -f "$p"/libonnxruntime*.so*
fi
cxx=(g++ -O2 -std=c++20 -I"$dep/include" -Wall -Wextra)
if [[ "${1:-}" != masks ]]; then
  g++ -O3 -std=c++20 -fopenmp RawClassic/precurve/study.cpp -o "$r/study" $(pkg-config --cflags --libs libraw lcms2 libtiff-4 json-c libcrypto)
  "${cxx[@]}" native/raw.cpp -o "$r/rawclassic" -lcrypto
fi
[[ "${1:-}" != raw ]] || exit 0
"${cxx[@]}" native/masks.cpp -o "$p/photomasks" -L"$dep/lib" -Wl,-rpath,'$ORIGIN' -lonnxruntime $(pkg-config --cflags opencv5) -lopencv_imgcodecs -lopencv_imgproc -lopencv_geometry -lopencv_dnn -lopencv_core -lcrypto -lz
[[ "${1:-}" == "" ]] || exit 0
mkdir -p "$(dirname "$dest")"
stage=$(mktemp -d "$HOME/.local/opt/.workflow-XXXXXX")
cp -a "$work" "$stage/ready"
if [[ -d "${C1_MODELS:-$root/PhotoMasks/AIModels}" ]]; then
  "$stage/ready/photomasks/photomasks" verify
else
  "$stage/ready/photomasks/photomasks" --help >/dev/null
  echo 'No model directory. Supply your own weights before inference.' >&2
fi
"$stage/ready/rawclassic/rawclassic" --help >/dev/null
if [[ -e "$dest" ]]; then
  mv -T "$dest" "$stage/previous"
fi
if ! mv -T "$stage/ready" "$dest"; then
  [[ ! -e "$stage/previous" ]] || mv -T "$stage/previous" "$dest"
  exit 1
fi
mkdir -p "$HOME/.local/bin"
for name in photomasks rawclassic; do
  link="$HOME/.local/bin/$name"
  [[ -L "$link" ]] || ln -s "$dest/$name/$name" "$link"
done
if [[ -e "$stage/previous" ]]; then echo "Previous installation: $stage/previous"; else rmdir "$stage"; fi
