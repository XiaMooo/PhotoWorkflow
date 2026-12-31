---
name: photo-masks
description: 独立使用本机 ONNX 生成人物、皮肤、头发、衣服、主体、背景、眼睛、嘴唇与正负点交互蒙版，辅助查找相似构图，按需通过 PhotoCraft 或 LightCraft 桌面 MCP 导入独立调整。无需 RAW 显影。
---

# 照片局部蒙版

把全局风格与局部选择分开。CC / NC 只做全局分色，除非用户要求局部调整，别给脸自动套保护。只要蒙版时交付灰度 PNG 和带透明度的 PNG，用户需要进编辑器时用下方可见 MCP 流程。PhotoCraft 与 LightCraft 是不同程序。

## 本机命令优先

直接调用 ~/.local/bin/photomasks，子命令 mask、face、point、pack、rank、verify。基础选区用 photomasks mask IMAGE NEW_DIR skin subject --feather 1.25，默认 ORT CPU。仅要求 OpenCV 时加 --backend opencv。其余推理保留 ORT。脚本命令用于开发调试。import-lc 和 import-pc 仍需连接可见 MCP 并检查目标。用法见 ~/Desktop/Work/PhotoWorkflow/README.md。

## 生成

可独立处理任何来源的同构图 sRGB 预览。使用 C++ 原生命令，不需要 Python 环境。默认读取 ~/Desktop/Work/PhotoWorkflow/PhotoMasks/AIModels。若路径改变可设 C1_MODELS 指向 AIModels。模型清单、通道含义与研究局限见 [模型说明](references/models.md)。不在技能中分发模型。

按功能使用用户有权使用的本地权重，不自动下载、不替换哈希。可用 photomasks verify 查看 available、missing、invalid，无需先通过 verify --all。pack 和导入不需要模型。mask 混合请求或 face --parse 返回 2 时，检查 masks.json 或 report.json 的 unavailable，告知缺少的功能及文件，只对实际生成并检查过的选区继续操作。返回 1 时先核对报错，不导入失败结果。

```sh
S="$HOME/.codex/skills/photo-masks"
P="$S/scripts"
photomasks mask "$PREVIEW" "$OUT" skin hair clothes subject background
```

- PREVIEW 选与目标完全同构图的 sRGB 预览，优先中性版。不要把有 ICC 的 ProPhoto 图直接当 sRGB。原图已旋转、裁切、畸变校正或局部变形时，先取得相同几何的渲染。OUT 必须是新目录。
- 按请求只生成需要的部位。默认输出按 EXIF 转正后的预览尺寸。与预览同画幅的高分辨率画布可追加 `--size 宽 高`。放大不会增加分割细节。检查 masks.json 的尺寸、覆盖率并看灰度图、边缘和误选。全黑、全白、对齐失败或模型不适用时不要导入。
- 白色代表选中。普通 PNG 给人查看，导入透明度使用带 -alpha 后缀的文件。模型输出是候选区域，头发与眼镜、皮肤与五官可能粘连。

## 眼唇、点选与相似构图

沿用上面的 PREVIEW、OUT。每条命令使用独立新目录。只在本机处理，保持原片和编辑器不变。具体限制见[实测记录](references/validation.md)。

```sh
photomasks face "$PREVIEW" "$OUT/face"
photomasks point "$PREVIEW" "$OUT/point" --point "$X" "$Y" 1 --point "$NX" "$NY" 0
photomasks rank "$PREVIEW" "$OUT/rank" --compare "$A" "$B"
```

- eyes 和 lips 是网格轮廓候选，分别含眼裂和扣除口腔的嘴唇。按 report.json 中 faces 的零基序号用 --index 选人，默认最高分。查看原尺寸 outline.png，尤其嘴角、眼角、遮挡和人物身份。--parse 只作诊断，classes.png 不能当蒙版。
- 点选用 EXIF 转正后预览的像素坐标，左上为零。给 1–6 个点，至少一个正点 1，负点 0 可省略。默认按点约束过滤后选最高分，指定 --candidate 0、1 或 2 可改选。连续交互用 --interactive 代替 --point，每行输入完整 JSON 点集，例如 [[100,200,1],[50,80,0]]，直到 EOF。检查 selection.png 和 report.json。无匹配应调点重试。不要导入候选缩图。新选区保持预览尺寸，只在几何和像素尺寸完全匹配时按下方流程用对应 -alpha.png。
- 相似度只按 report.json 的 ranking 供人工选片，不能当质量排序或自动删片。MatchLook、旋转和修复仍属研究。

## 两个编辑器的批量导入

按需阅读[批量导入](references/editors.md)。PhotoCraft 使用透明度，LightCraft 使用原生 SegMask。保持用户选择的编辑器和镜头处理。原生 ONNX Runtime 通过 CPUExecutionProvider 推理。基础命令有八种输出 face、skin、body、hair、clothes、person、subject、background。body 指脸外皮肤。

## 导入 PhotoCraft

1. 先检查当前窗口和连接。用 `python "$P/pc.py" session_list '{}'` 查看返回文本中的 session.documents 和 active，再用 doc_inspect 确认目标路径、宽高、现有选择、图层及 revision。pc.py 通过 photocraft-cli mcp --bridge 连接可见窗口，PC_PORT 默认 17984，PC_TOKEN 为令牌文件路径。已连接时不再开窗。若无连接见 [连接说明](references/bridge.md)。
2. 仅在确认的目标文档上工作，使用绝对路径。要新开样片时运行 `python "$P/pc.py" doc_open '{"path":"portrait.jpg"}'`，文件应位于窗口的读目录。已有选区、活动路径、快速蒙版或未解决的编辑冲突先处理，保留用户未保存的工作。
3. 逐个导入，每次使用最新 revision。示例
```sh
photomasks import-pc "$TARGET" "$REV" "$OUT" skin
```
命令载入 PNG 透明度为选区，校验边界，在当前文档增加曝光为 0 的调整层并验证 hasMask。仅关闭命令新开的未改动蒙版标签。中途失败需重新检查活动文档、选区和历史，不盲重试。用户只要蒙版时不要擅自修改曝光。
4. 需要保存时选择全新 .pcraft 文件，调用 doc_save 并用 photocraft-cli info 读取磁盘文件核对图层名、尺寸、深度、hasMask。检查显示效果并说明预览或母版、实际覆盖部位和缺陷。保留 RAW 和原项目。

## 眼唇与点选结果交接

先确认目标人物、原图尺寸与 outline.png。眼位偏差过大时保留拒绝结果，勿直接使用旧轮廓。eSAM 未命中时可补目标内的正点，保留已有负点，最多六点。只在用户需要导入时按已核实的同图目录打包，单个目录也可以。交互模式使用具体成功轮次目录。

```sh
photomasks pack "$TARGET" "$OUT/combined" "$OUT/face" "$OUT/point"
```

然后用 combined 作为批量导入目录，选择 eyes、lips、selection 中需要的名称。PhotoCraft 适合眼唇细小软边。LightCraft 0.24.0 使用原生 SegMask，网格最大 1024²，有重采样和量化损失。--brush 为后备。勿通过停用镜头校正绕过几何检查。相对曝光和旋转的实验需要同图基线，不能直接应用到用户照片。详见 ~/Desktop/Work/PhotoWorkflow/PhotoMasks/references/validation-v2.md。
