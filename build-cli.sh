#!/usr/bin/env bash
# Arch workstation shortcut. CMake owns compilation and installation.
set -euo pipefail
cd "$(dirname "$(realpath "$0")")"
dest="$HOME/.local/opt/photo-workflow-cli"
build=.native/cmake
opts=(-DSYSTEM_DEPS=ON -DBUNDLE_ORT=OFF -DCMAKE_PREFIX_PATH=)
if [[ ${SYSTEM_DEPS:-0} != 1 ]]; then
  bash native/deps.sh
  opts=(-DBUNDLE_ORT=ON "-DCMAKE_PREFIX_PATH=$PWD/.native/deps/usr")
else
  build=.native/system
fi
cmake -S . -B "$build" -DCMAKE_BUILD_TYPE=Release "${opts[@]}"
case "${1:-}" in
  masks) cmake --build "$build" --target photomasks; exit ;;
  raw) cmake --build "$build" --target rawclassic; exit ;;
  stage|'') ;;
  *) echo 'Usage: build-cli.sh [stage|raw|masks]' >&2; exit 2 ;;
esac
cmake --build "$build" --parallel "${CMAKE_BUILD_PARALLEL_LEVEL:-3}"
if [[ ${1:-} == stage ]]; then
  if [[ -e .native/stage ]]; then mv .native/stage "$(mktemp -d .native/old-stage.XXXXXX)/previous"; fi
  cmake --install "$build" --prefix "$PWD/.native/stage"
  exit
fi
names=(photomasks rawclassic photo-handoff)
mkdir -p "$HOME/.local/bin" "$(dirname "$dest")"
for name in "${names[@]}"; do
  link="$HOME/.local/bin/$name"
  if [[ -e "$link" || -L "$link" ]]; then
    [[ -L "$link" && $(readlink "$link") == "$dest/"*"/$name" ]] || {
      echo "occupied: $link" >&2; exit 1
    }
  fi
done
if [[ -e "$dest" ]]; then
  [[ -x "$dest/rawclassic/rawclassic" && -x "$dest/photomasks/photomasks" && ! -L "$dest" ]] || exit 2
fi
stage=$(mktemp -d "$HOME/.local/opt/.workflow-XXXXXX")
cmake --install "$build" --prefix "$stage/ready"
# Only link private data into this workstation's installation.
mv "$stage/ready/photomasks/AIModels" "$stage/guide"
ln -s "$PWD/PhotoMasks/AIModels" "$stage/ready/photomasks/AIModels"
ln -s "$PWD/RawClassic/stages" "$stage/ready/rawclassic/stages"
for name in "${names[@]}"; do "$stage/ready/bin/$name" --help >/dev/null; done
if [[ -e "$dest" ]]; then mv -T "$dest" "$stage/previous"; fi
if ! mv -T "$stage/ready" "$dest"; then
  [[ ! -e "$stage/previous" ]] || mv -T "$stage/previous" "$dest"
  exit 1
fi
for name in "${names[@]}"; do ln -sfn "$dest/bin/$name" "$HOME/.local/bin/$name"; done
if [[ -e "$stage/previous" ]]; then echo "Previous installation: $stage/previous"; fi
