---
name: raw-development
description: 单独用 SpektraLab 显影、胶卷印放、颗粒控制或 RawClassic CC、NC 分色，交付 16 位 TIFF 母版。
---

# RAW 显影

先读[桌面协作及镜头规则](../photo-workflow/references/session.md)和[本机 MCP 连接](../photo-workflow/references/local.md)。默认在 SpektraLab 校正一次，如已执行则下游禁止再次校正，保留用户已有编辑。 未选路线时按[分支选择](../photo-workflow/SKILL.md)询问。只要显影时停在母版。使用 ~/Desktop/Work/PhotoWorkflow/RawClassic/branches/README.md 的新任务目录和命令。

## RawClassic

使用本机 C++ 原生命令，从任意目录运行 `rawclassic "$RAW" nc --dr 200 --ev 0 -o "$NEW_JOB"`，可改 cc。命令自建任务目录与副本，输出母版和校正记录。已有任务保留原状，给新版本另建目录。用户明确关闭镜头校正才加 --no-lens。每次必须明确选定一个 DR 档位（100、200、400），不支持 auto。示例 200 只用于说明。用户未指定且未委托选档时先询问。复现旧版用 100。EV 独立设定，默认 0，不随 DR 自动增减。核实输出 JSON 及 handoff.json 的 dr、ev。使用 S4，Sony 响应未经富士机身标定。无自动蒙版、无镜头校正。核对输出 EXIF，交接时标明由 LightCraft 默认校正一次。纯 gamma 1.8 的 ProPhoto 原色 ICC 与标准 ROMM 有区别，交接时说明。

## SpektraLab 做正常显影

1. 选标准显影版本的胶卷，再确认相纸。换胶卷可能连带换纸。默认不迫冲、不拉冲。仅在明确想要显影变化时选相应版本。
2. 在显影前调技术白平衡和 Film Exposure。根据主体、Latitude 和 Scene Placement 安排重要高光与阴影，检查各 RGB 通道。正常曝光随场景决定，允许点光源溢出。胶片响应非线性，输入曝光、显影强度与成片提亮不可互换。界面点击顺序也不代表渲染顺序。
3. 需要重新测光时先 Process，再微调印放亮度和配色。检查相纸输出，避免在这一步压死暗部或截白。默认保留胶片和相纸特性，额外创意曲线留给 LightCraft。已经剪裁的细节需回到上游重新输出。
4. 默认保留原生颗粒。需要干净母版时在 Pre-Dev → Film Format → Grain 关闭并重新渲染。此开关影响预览和导出。光晕、眩光分别决定。颗粒随胶片、画幅、曝光和局部密度变化，别用固定乘性噪声替代，也别重复加颗粒。

在用户可见窗口用 MCP 核对历史、检查点和参数。branches/film.py 仅用于全新默认 Portra 400 与 Supra Endura，其他配方按本机连接说明操作。

## 母版

输出全分辨率无损 RGB TIFF，每通道 16 位，嵌入 ProPhoto RGB ICC。跳过 DI、提前缩图与锐化。使用 ../lightcraft/scripts/check_handoff.py 检查。记录原片与母版路径、设置、镜头处理、尺寸和 ICC。

## SpektraLab 扫描分支

用户要求冲扫、SP3000 / Frontier、诺日士 / Noritsu 或中性扫描时，从负片显影直接进入 RGB 扫描，跳过相纸。常规印放保留原流程。只要求扫描而未指定风格时用 neutral。日常版左栏相纸列表的数字分组可选择 RGB 扫描。用 get_schema 核对 rgbScan、scanStyle 和 scanStrength。编辑 params.rgbScan=true，scanStyle 取 neutral、frontier 或 noritsu，scanStrength 为 0 至 100。0 绕过风格，保留扫描反转。返回相纸设 rgbScan=false。不要把 scanFilm 或 DI 当作 RGB 扫描。读回设置并查预览。两种风格是近似模拟，满强度可能加重反差，不预设固定曝光差。对比时保持同一曝光、胶卷、颗粒和镜头处理。脚本用 branches/film.py 的 --scan 和 --strength，参见分支 README。保持镜头只校正一次。
