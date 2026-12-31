---
name: lightcraft
description: 单独通过可见 LightCraft MCP 导入母版、比较照片、检查光学校正、曲线调色及导出成片。
---

# LightCraft 桌面调色

先读[桌面协作及镜头规则](../photo-workflow/references/session.md)和[本机 MCP 连接](../photo-workflow/references/local.md)。默认全程校正一次。RawClassic 或确认未校正的母版在这里开启镜头配置，SpektraLab 已校正则所有下游光学校正保持关闭。历史不明先核实，保留用户已有编辑。 先用 doc_inspect 验证连接，再按绝对路径查询、按需导入和选片。读 get_develop，确认上游未重复校正。仅需调色时沿用现有文档。标准分支任务可按 ~/Desktop/Work/PhotoWorkflow/RawClassic/branches/README.md 使用 branches/light.py。用户选定单张后核对活动 ID，避免批量误改。调整前留存参数，调整后读回并查 ui_screenshot。

以下 TIFF 要求用于 RAW 分支母版。RawClassic 自定义 ProPhoto 原色 gamma 1.8 会触发描述复核，核对来源、ICC 和其他字段，勿只改标签。其他输入按实际规格检查。

需要外部选区时读 [photo-masks](../photo-masks/SKILL.md) 和[导入限制](../photo-masks/references/editors.md)。默认使用原生 SegMask，--brush 为后备。保留已有几何和镜头校正。

## 交接和成片

- 导出全分辨率、每通道 16 位、嵌入 ProPhoto RGB ICC 的无损 RGB TIFF。使用常规彩色输出，跳过 DI/Cineon、提前缩图及输出锐化。核实实际文件、有效画幅和色彩配置。RAW 标称尺寸可能含非成像区域。
- 运行 `python3 <技能目录>/scripts/check_handoff.py "母版.tif"` 检查文件头。加 `--optics "develop.json" --lens-stage lightcraft（上游已执行则改用 spektralab，明确关闭用 off）` 可同时检查 LightCraft 读取的设置。非零退出时看具体差异。通过仅说明所查字段符合默认值，另需核实上游历史、实际画面和设置来源。
- 交接时逐张记录源文件与母版路径、镜头配置、各项目支持情况、启用状态和实际验证依据、胶卷与纸、曝光、颗粒、尺寸和 ICC。未知项明确写出。可随交付记录在报告中，避免覆盖软件自己的 sidecar。
- 在 LightCraft 里用曲线控制整体反差或柔和感，再按需要做 HSL、局部蒙版和色彩风格。检查自动调整和预设是否叠加。保留母版。
- 最后按目标尺寸一次抗混叠缩小，优先面积平均或经验证的低通重采样。大倍率直接双线性缩图可能让颗粒混叠变粗。比较时统一画幅、构图、输出尺寸和观看比例。按需轻锐化，网页图转换到 sRGB 并嵌入配置，避免只改标签。
- 全图看色调和构图，100% 看边角、纹理和颗粒。报告实际输出路径、已验证项和仍有疑问的环节，区分预览、母版和最终成片。
