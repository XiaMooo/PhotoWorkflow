# PhotoMasks 独立模型与编辑器接口

> **仅推理需要自备对应权重。** 无需凑齐模型，运行 `photomasks verify` 查看可用功能。 参考来源为 Windows 版 Capture One 16.7.3.3328 的 `AIModels` 目录。参阅[来源、许可和参数比对](MODELS.md)，确认使用权限后设置 `C1_MODELS`。

本项目管理照片分割、选片、匹配参考图和修复研究。蒙版由 $photo-masks 调用。其他模型的研究进度见 NEXT.md。

日常使用原生 `photomasks`，详见[项目入口](../README.md)。下面的 Python 示例仅供复现实验和旧版结果。重建研究环境时在此目录运行 `uv venv --python 3.12.12 .venv` 和 `uv pip install --python .venv/bin/python -r requirements.txt`。

本机 Windows 卷 Capture One 16.7.3.3328 的 AIModels 目录快照。21 份文件，共 911363086 字节。保留 Common 和 DirectML 原路径。仅在本机使用，勿上传权重。manifest.json 保留逐文件 SHA-256、大小、全量输入输出及 opset。请自行准备有权使用的权重。

在本目录执行，目标必须是新目录。独立的 Python 环境含 onnx、onnxruntime、numpy 和 pillow。

```sh
PY=.venv/bin/python
photomasks verify
"$PY" scripts/masks.py fixtures/neutral.jpg trial skin subject
cmp trial/skin.png smoke/skin.png
cmp trial/subject.png smoke/subject.png
```

脚本默认读本目录的 AIModels，C1_MODELS 或 --root 可覆盖。实际在本机 CPU 上生成 smoke，与旧样本逐字节相同。输入须为与目标几何一致的 sRGB，白色为选中。记得检查边缘。参见 [PhotoCraft 和 LightCraft 批量导入](references/editors.md)。

先读 [进度](references/models.md)、[研究任务](NEXT.md)、[静态分析](references/pipeline.md)。原有简表 onnx-io.txt 可能省略输出，以 manifest.json 为准。

## 五官、点选与选片

在项目目录执行。所有输出目录都须新建，样片与试验产物限本机。坐标按 EXIF 转正后的 sRGB 原尺寸计算，左上角为 (0,0)。这些命令不会连接编辑器。

```sh
PY=.venv/bin/python
D=experiments/replay
"$PY" scripts/detail.py face fixtures/neutral.jpg "$D/final-face" --parse
"$PY" scripts/detail.py point fixtures/neutral.jpg "$D/point" --point 1100 1400 1 --point 1100 3000 0
"$PY" scripts/study.py fixtures/neutral.jpg "$D/final-study"
PHOTO_REPORTS="$D" "$PY" scripts/test_detail.py -v
# 可选，需要系统 OpenCV 5、pkg-config 和 C++ 编译器
sh scripts/opencl_check.sh "$D/gpu"
```

- face 默认选置信度最高的脸，按 report.json 的 faces 顺序用 --index 指定零基序号。eyes、lips 为网格多边形，检查 outline.png 的原尺寸轮廓。--parse 只增加分割诊断。classes.png 存原尺寸类别编号，画布外填 0，不可作透明度。
- point 允许 1–6 个点，每个点为 X Y 标签，1 选中，0 排除。可加 --candidate 0、1 或 2 指定候选。检查 report.json、selection.png 及同名 -alpha.png。候选缩略图为 256 方形。未满足点约束时不导出选区。
- 连续点选用 `"$PY" scripts/detail.py point fixtures/neutral.jpg "$D/live" --interactive`。出现 ready 后逐行输入完整 JSON 点集，例如第一行 `[[1100,1400,1]]`，第二行 `[[1100,1400,1],[1100,3000,0]]`。每轮写到 round-NNN，模型调用记录在父目录，Ctrl-D 结束。没有跨进程缓存。
- 相似度排序用 `"$PY" scripts/study.py "$REFERENCE" "$D/rank" --compare "$A" "$B"`。查看 report.json 内 ranking。去掉 --compare 会跑完整研究，包括合成污点、色调干预与变体对照。只对本项目样片运行完整研究，脚本使用固定坐标。
- 参见[实测与失败案例](references/validation.md)。记录内命令用项目目录作为工作目录。

## 第二轮交接

[实测结果、样片限制与复测方法](references/validation-v2.md)。把同一张照片产生的多种选区打包给两个编辑器。先检查轮廓与选区，拒绝错位、空结果和不匹配的源文件。

```sh
.venv/bin/python scripts/pack_masks.py "$TARGET" "$OUT/combined" "$OUT/face" "$OUT/point"
```

打包后的目录交给 scripts/batch_pc.py 或 scripts/batch_lc.py，部位名称可用 eyes、lips、selection。详见 [编辑器说明](references/editors.md)。这一步不自动调整曝光。
