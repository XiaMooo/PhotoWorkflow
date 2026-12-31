#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p .native/deps
cd .native
fetch() {
  local pkg=$1 sha=$2
  if ! echo "$sha  $pkg" | sha256sum --check --status 2>/dev/null; then
    for mirror in https://geo.mirror.pkgbuild.com/extra/os/x86_64 https://mirrors.tuna.tsinghua.edu.cn/archlinux/extra/os/x86_64 "https://archive.archlinux.org/packages/${pkg:0:1}/$3"; do
      curl --max-time 60 -fsSL "$mirror/$pkg" -o "$pkg" && echo "$sha  $pkg" | sha256sum --check --status && break
    done
  fi
  echo "$sha  $pkg" | sha256sum --check
  bsdtar -xf "$pkg" -C deps
}
fetch nlohmann-json-3.12.0-3-any.pkg.tar.zst ee80739bc75fbec384b78751143f2561d058985899b435fd68e55ad068f75f04 nlohmann-json
fetch onnxruntime-cpu-1.32.0-2-x86_64.pkg.tar.zst 61d60878c71934e7b13df5dd2de3c720eb06d44c23b3793596b529649ebf2152 onnxruntime-cpu
