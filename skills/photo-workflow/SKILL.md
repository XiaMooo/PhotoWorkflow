---
name: photo-workflow
description: 用户要从 RAW 修到成片、选显影路线、比较两条分支或协调多阶段修图时使用。负责用户选择、避免镜头重复校正和交接到 LightCraft MCP。单阶段任务直接用对应技能。
---

# 从 RAW 到成片

本机项目根目录为 `~/Desktop/Work/PhotoWorkflow`。显影程序分别位于 RawClassic 和 SpektraLab，蒙版模型和样片位于 PhotoMasks。RawClassic 与蒙版分别调用 ~/.local/bin/rawclassic 和 ~/.local/bin/photomasks 原生 CLI，日常使用无需 Python 环境。

## 让用户决定显影路线

先确认输入和交付目标。咨询只解释。已有 TIFF 或已选定的母版直接进入下游。用户已指定路线或明确指定 CC、NC、具体胶卷时沿用选择。若用户明确委托选择，说明依据并继续。其余需要显影且未定路线的任务，先给用户以下选项并等待选择，期间只做只读检查。

- SpektraLab 适合选择胶卷、颗粒、相纸印放或 RGB 扫描（中性、Frontier、Noritsu）。
- RawClassic 适合直接尝试 Classic Chrome（CC）或 Classic Negative（NC）分色。
- 两者对比时从同一 RAW 分别输出，统一构图和观看比例。不得把两套处理串联。用户只要对比就停在对比视图，需继续做单张成片时让用户选定母版。

## 全程负责交接

按阶段读取下列技能文件并继续执行到用户要求的终点。单独调用某阶段不扩大范围。遵循[桌面协作规范](references/session.md)与[连接方法](references/local.md)。

1. 保存原片，按照片与分支建独立版本。读 [raw-development](../raw-development/SKILL.md) 完成选定显影。记录原片路径、分支、曝光、配方、颗粒与镜头处理历史，逐张对应母版。
2. 验证全分辨率 16 位 RGB TIFF、内嵌 ICC 和画面。上游剪裁严重时回到对应分支调整，保留旧版。
3. 读 [lightcraft](../lightcraft/SKILL.md)，通过可见 MCP 导入并核对活动照片、路径和实际参数。按目标做曲线、反差、色彩调整。有局部选区需求才读 [photo-masks](../photo-masks/SKILL.md)。先核对目标编辑器支持的导入方式，勿自动切换应用。
4. 需要成片时按用户规格导出新文件，查验实际文件和预览。汇报所选路线、母版与成片路径、校正情况和未验证项。保留用户可查看的窗口。

## 默认开启镜头校正，每张照片全流程最多一次

用户明确关闭时尊重选择。每张母版独立记录校正环节，比较时两条分支分别核对。保留用户已有编辑。

- SpektraLab 默认在显影时匹配镜头并开启 decode.lensCorrection。上游已执行后，LightCraft 保持镜头配置、去色差和手动光学校正关闭或中性。即使上游只支持部分项目，也不在后续补做第二轮。
- RawClassic 不做镜头校正。核对 TIFF 的机身、镜头、焦距和光圈后，默认在 LightCraft 开启一次 optics.lens_profile。SpektraLab 确认完全未执行时也走这条路线。已经开启则沿用。
- 历史不明、配置缺失或匹配歧义时先核实，避免猜测型号或重复应用。记录实际支持项和未校正项。EXIF、Lensfun 下载或开关本身不能证明校正有效，核对渲染和边缘。导入后、套预设后、输出前读回设置，发现冲突先保留原编辑。
