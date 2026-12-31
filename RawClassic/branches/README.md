# RAW 双分支交接

本机从 ~/Desktop/Work/PhotoWorkflow/RawClassic 执行。每张照片使用新 JOB 目录。保留原片，把副本放在 JOB/source 下。两条路线可选其一，需要并排比较才都跑。Lensfun 数据下载不等于已应用校正，默认开启，全流程最多一次。

```sh
D=$(mktemp -d "$HOME/Pictures/RAW-XXXXXXXX")
mkdir "$D/source" "$D/masters"
cp "$RAW" "$D/source/"
R="$D/source/$(basename "$RAW")"
```

- RawClassic 运行 `python branches/classic.py "$R" nc --dr 200 --ev 0`，可改 cc。必须显式传入一次 --dr 100、200 或 400，不支持 auto。复现旧版选 100。EV 独立设定，默认 0。使用 precurve/study 的 S4 与所选档位的本机表，Sony 相机 RGB 尚未与富士响应标定。输出自定义 D50 ProPhoto 原色、纯 gamma 1.8。复制有限 EXIF，不传方向或旧缩略图。旧版研究脚本需重编渲染器时，在 RawClassic 目录执行 `g++ -std=c++20 -O3 -fopenmp precurve/study.cpp -o precurve/study $(pkg-config --cflags --libs libraw lcms2 libtiff-4 json-c libcrypto)`。
- SpektraLab 在可见窗口打开 R，核对原片及状态。新任务无窗口时用 spektralab "$R"。运行 `python branches/film.py "$R"`。仅适用全新默认 Portra 400 和 Supra Endura，保留颗粒，匹配成功时默认开启上游校正。有编辑历史或其他配方时按技能手动通过桌面 MCP 交接。导出记录中为初始文件名，后移动到 masters。
- 核对 masters 中的文件后，在已开启 7980 控制端口的可见 LightCraft 窗口上运行 `python branches/light.py "$D"`。只引用母版，核对路径和 optics，单张进入详情，两张进入比较。异常时查 import.json、图库路径及用户当前选片，勿重置或重复导入。不要对旧任务重跑覆盖检查记录。
- 默认校正一次。SpektraLab 已执行则下游禁止再校正，即使只支持部分项目。未匹配时交给 LightCraft。RawClassic 未校正时在 LightCraft 核对机身、镜头、焦距和光圈并检查是否匹配到支持的配置。LightCraft 默认对确认未校正的新母版开启镜头配置。检查实际匹配及渲染，开关不证明生效。明确关闭时给 film.py 和 classic.py 加 --no-lens。旧母版无路由记录时手动核实历史。蒙版研究见独立的 ../../PhotoMasks/README.md。

## 彩色负片扫描

用全新任务目录和可见的 SpektraLab 桌面 MCP。默认不带 --scan，走相纸印放。下列命令分别用于单种扫描或三种风格对比，每次任务只选一行。

```sh
python branches/film.py "$R" --scan frontier --strength 60
python branches/film.py "$R" --scan neutral noritsu frontier --strength 100
```

三张同时交给 branches/light.py 时全部加入图库，显示 Frontier 和 Noritsu。由 SpektraLab 校正后全部跳过下游镜头校正。可把 ../SpektraLab/experiments/rgb-scan/compare-masters.html 复制到三张对比的任务根目录，直接查看 MCP 预览。
