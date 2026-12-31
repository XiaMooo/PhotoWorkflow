# Capture One 16.7.3.3328 的富士模拟与肤色分割

只读静态核查。ImgCoreDll.dll SHA-256 为 36eaa53c4086e3fdb2c3c78b62cc1e03c236fa4e45a16d8d5b5ec69f8abfd8a4。以下位置为十六进制 RVA。以 PE 异常处理表确定代码段，归并 chained unwind，跟进直接 call、尾跳以及部分虚表。可达性只描述可能路径，不代表运行频率或实际执行。未执行 Windows 程序，未读取私有 LUT 数值。

## 富士模拟和蒙版

- 1463110 在 1463E43 检查设置 +FC0D，1463E58 调 14674C0。X-T4 对应虚表的 +340、+348、+358、+360 分别指向 197ABE0、187AEE0、197AC80、197A7B0。后两个函数有 GetAsShotFilmSimulation 和 GetDynamicRangeSetting 字符串。未见这些调用接收分割图。
- CC 和 Classic Neg 共用变换构造路径。1468CA0 调 127DAD0，后者在 127DD27 调 13207F0。三段资源依次对应三维 LUT、曲线和三维 LUT。1468F02 写设置 +1E0，1468F1D 至 1468F28 将组合变换交到 +DF0。前者来自 17 点灰轴采样，不能代替完整颜色变换。
- 灰轴验证走 131CF90 → 131D0C0 → 131CFA0 → 131E080。观察到变换对象、输入输出图像、宽高、步幅和格式，没有看到单独的分割图参数。15761C0、15781F0、15795D0 也调用同一处理接口。尚未证明这些调用点的 +10F8 与上述 +DF0 为同一对象，不能声称完整追通最终导出。
- 1463110 在 1464679 另调 14627B0，1462B64 有 SettingsToSettingsEx 处理 mask handle 的诊断。1462BFF 在指针为空时跳过 1462C04 的 14CD260，后者含 Composite mask has duplicate cache IDs。上层有通用蒙版支持。这不能证明选择 CC 或 NC 会创建人脸蒙版。
- 正对照为含 FindSkinMask failed 的 137BBF0 → 1395520 → 1395110 → 1394FE0 → 1396CC0 → 149B880。SkinMaskDetectorONNX 虚表 2587248，+18 的 149B900 跳到 149B470，其内部提示 RGB 32f。149AF80 引用皮肤模型文件名。反向核对时，137BBF0 也可经 1395520、136E6B0、1376930、175CF90 进入 1463110。分割流程能走到显影设置，不足以推出显影会调用分割。
- 从 14674C0、1463110、131D0C0 和三个上述调用者，直接调用图均未走到 137BBF0、1396CC0、149B880、149B470、149AF80、14957A0 或 1488A00。不能排除未解析的间接调用、外部预计算蒙版、GPU 处理或独立的非 AI 颜色选择。

## MatchLookColor

本机模型输入 1×3×384×384，输出 1×68。13AC150 中 13AC235 调 1488A00，1488A8A 引用 MatchLookColor.onnx，13AC2CD 经虚表 +10 调用推理提供者。13AC310 按四字节元素计算长度。按起点偏移、长度、构造函数和 RTTI 得到以下零基分组，尚未标定每项量纲或正负方向。

| 索引 | 关联对象 | 调用位置 |
|---|---|---|
| 0–4 | 该分支未确定 | — |
| 5–6 | MatchLookHighlightShadow | 13AC333 |
| 7–8 | MatchLookWhitesBlacks | 13AC447 |
| 9–13 | MatchLookLevelsColorBalance | 13AC561 |
| 14–23 | MatchLookColorBalance | 13AC67A |
| 24–47 | MatchLookBasicColorEdits | 13AC6C7 |
| 48–67 | MatchLookCurves | 13AC711，13AE83B 取 0x50 字节 |

这是全局调色参数向量。它没有对应每个像素的空间维度。RawClassic 的 75% 肤色保护属于另加的可选混合方法。

## 进一步验证

在 Windows 新建无图层的同一 RAF 变体，固定白平衡和曝光，分别以基础曲线、CC、Classic Neg 和主动创建人物蒙版作对照。用推理调用记录与图像缓冲区流向核对。仅记录模型文件访问容易受预加载和缓存干扰。当前未做该动态试验。
