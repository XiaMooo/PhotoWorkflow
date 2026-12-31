# 批量导入已检查的选区

TARGET 是用于分割的同一个 sRGB 文件的绝对路径，OUT 为 photomasks mask 或 pack 的输出目录。只传用户需要的名称。两个导入命令均保留已有蒙版，遇到重名时停下核对。不要把同一部位的重叠蒙版同时提亮。skin 包含 face 与 body，person 还覆盖衣服和头发。subject 和 background 为另一模型的互补预测。

## PhotoCraft

通过 [桌面桥](bridge.md) 确认路径、选区和当前 revision 后执行。当前文档与透明 PNG 必须在可读取范围内。

```sh
photomasks import-pc "$TARGET" "$REV" "$OUT" face skin body hair clothes person subject background
```

逐层载入 PNG 透明度，保留软边。每添加一个曝光调整层，检查选择边界、图层蒙版和新 revision。中断后从已核实的进度继续。另存新项目后用 photocraft-cli info 查验。目标与预览来自不同文件时，必须先核对几何，再用 `photomasks import-alpha "$TARGET" "$REV" "$ALPHA" "$LABEL"` 导入单张已对齐的 RGBA PNG。

## LightCraft

先读 本机 ~/.codex/skills/photo-workflow/references/local.md。选择且仅选择目标，核对路径、原始尺寸和方向。默认连接 127.0.0.1:7980，可通过 --addr 指定其他本机端口。BACKUP 必须为新文件，保存修改前的 develop 设置。

```sh
photomasks import-lc "$TARGET" "$OUT" "$BACKUP" face skin body hair clothes person subject background
```

LightCraft 0.24.0 默认通过 set_develop 追加具名 prompt 组件及原生 SegMask，初始调整为零。无需安装 SAM 3。输入为白色选中的灰度 PNG。按原片长边取方形网格，最大 1024，覆盖率转为 logit，乘 8 后量化到有符号字节，再用裸 DEFLATE 和 Base64。存在重采样和量化误差。重跑 AI 选区可能替换外部数据，保留原 PNG。可参考 [SegMask 源码](https://github.com/storytold/lightcraft/blob/v0.24.0/crates/develop/src/segmask.rs)。

仅指定 --brush 才使用旧画笔近似。普通区域长边 320、眼唇按原图长边上限 1536 的网格上用灰度 128 划分选区，逐行转为笔触，flow 和 density 使用 0 至 100。细发、边缘和半透明区域存在近似。有裁切、旋转、透视或正在应用镜头畸变校正时停止，避免错位。需要时将已经完成几何处理的照片另存同构图 sRGB 副本，再在副本上做局部工作，保留原始母版和校正记录。切勿为导入停用已有校正。

读回 get_develop 核对名称、可见性和 seg 数据或笔触数。在 mask.adjust 等命令返回这些字段时检查 appliedMasks 和 maxMasks，mask.select 只确认选中，实际限制随图片尺寸变化。查看覆盖和局部渲染，未经要求不要改变曝光。MCP 能保存 seg 字段不证明渲染器能解码该数据。未验证的格式不得用于交付。
