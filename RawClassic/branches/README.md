# RAW 双分支交接

每张照片使用新任务目录，保留原片。每张母版只校正一次，校正记录与 TIFF 的 SHA-256 绑定。

## RawClassic

~~~sh
rawclassic "$RAW" nc --dr 200 --ev 0 -o "$JOB"
~~~

JOB 必须尚不存在。风格可选 cc 或 nc，显式给出一次 --dr 100、200 或 400。EV 默认为 0。Sony 相机 RGB 尚未与富士响应标定。输出为 16 位 TIFF，使用 D50 ProPhoto 原色和纯 gamma 1.8。默认交给 LightCraft 校正镜头，明确关闭时加 --no-lens。

## SpektraLab

为工作副本准备新目录。用可见窗口打开副本，核对默认 Portra 400、Supra Endura、颗粒开启和曝光补偿为 0。已有编辑或需要其他配方时，按[显影技能](../../skills/raw-development/SKILL.md)逐步操作。

~~~sh
JOB=$(mktemp -d "$HOME/Pictures/RAW-XXXXXXXX")
mkdir "$JOB/source" "$JOB/masters"
cp "$RAW" "$JOB/source/"
R="$JOB/source/$(basename "$RAW")"
spektralab "$R"
~~~

窗口就绪后，选择以下一条命令。第一条为相纸印放，后两条为负片 RGB 扫描。强度范围为 0 到 100。

~~~sh
photo-handoff film "$R"
photo-handoff film "$R" --scan frontier --strength 60
photo-handoff film "$R" --scan neutral noritsu frontier --strength 100
~~~

自动核对选片和历史、创建检查点、保存预览和编辑参数，导出到 masters。匹配到镜头配置时优先在 SpektraLab 校正，未匹配则交给 LightCraft。明确关闭时加 --no-lens。核对实际渲染，开关本身无法证明生效。

## LightCraft

~~~sh
photo-handoff check "$TIFF"
photo-handoff light "$JOB"
~~~

第二条命令会操作已开启 7980 控制端口的可见 LightCraft 窗口。先核实交接记录和母版，再引用导入并检查 optics。只为新导入、未编辑且 EXIF 完整的待校正母版开启镜头配置。上游已校正的母版保持下游校正关闭。单张进入详情，两张进入比较，三种扫描风格同时导入时比较 Frontier 和 Noritsu。出现冲突先查看记录及用户当前选片，勿重置或重复导入。

单独检查 develop 设置时用 `photo-handoff check "$TIFF" --optics develop.json --lens-stage lightcraft`。按记录选择 lightcraft、spektralab 或 off。检查设置前须确认文件和设置属于同一张照片。
