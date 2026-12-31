#!/bin/sh
# Run from PhotoMasks. OpenCV 5 is an optional system dependency.
set -eu
out=${1:?choose a fresh output directory}
mkdir -p "$(dirname "$out")"
mkdir "$out"
PYTHONPATH=scripts .venv/bin/python - "$out" <<'PY'
from local_onnx import Run,read,rgb,chw
from pathlib import Path
import sys
r=Run(Path(sys.argv[1])/'ref')
x=chw(rgb(read('fixtures/neutral.jpg'),256)/255)
x.tofile(r.out/'mesh.raw')
f=r.model('faceMesh')
for i in range(5): y=f(x)[0]
r.save(result=y.tolist())
PY
c++ -std=c++17 scripts/opencl_check.cpp $(pkg-config --cflags opencv5) -lopencv_dnn -lopencv_core -o "$out/bench"
OPENCV_LOG_LEVEL=INFO "$out/bench" "${C1_MODELS:-AIModels}/Common/FaceMesh/faceMesh.onnx" "$out/ref/mesh.raw" >"$out/mesh.log" 2>&1
grep -E 'device=|finalize\(\) backend|requested_target|WARN' "$out/mesh.log"
