# 本机 Capture One 16.7.3 模型

已核对 21 份 ONNX。五份是 Common 中同用途的 DirectML 变体。按功能算，SAM 编码器与解码器合并为一项，共 15 项。具体名称和输入输出摘录见 [张量清单](onnx-io.txt)，多输出只列前四项。版本变化要重查。命名和张量形状不能证明预处理或后处理的实际实现。

| 模型 | 可用程度 |
|---|---|
| skinMasking | 在 A7C II 单人样片上验证了 RGB 0–1、512 方形、NHWC 和六通道 softmax。实测通道 0 为背景，1 近似头发，2 为脸外皮肤，3 为脸，4 为衣服，5 有眼镜等响应，未确定精确类别。skin 合并 2 和 3，person 合并 1–5。多人图不区分人物身份。 |
| subjectMasking | 同一张人像上 RGB 0–1、320 方形、NCHW、首路输出可分离主体。background 取补集。NC 成片曾漏掉白衣，优先中性版。人像还可对比 person。 |
| faceDetection、faceMesh | 已接通检测、五点校正、478 点回投。eyes、lips 为网格轮廓，需复核嘴角与遮挡。 |
| faceParsingFP16 | 513² 14 通道对齐和逆变换可运行，眼、唇假设类与网格 IoU 0.790、0.438。下唇漏选，仅诊断。 |
| eSamEncoder、eSamDecoder | 交互正负点和三候选回投已测。最多 6 点，候选不符时拒绝输出。 |
| similarity、autoRotation | 1280 维余弦排序可辅助找相似构图。旋转 25 类峰值未标定。 |
| MatchLookColor、Brightness、Exp、Bw | 68、2、3、7 维，曝光和冷暖干预已测。Color 的 63 项静态分组见[分析记录](pipeline.md)，数值未标定。 |
| beautyMarks、dust、blemishRemoval | 人工黑点定位已测，dust 低分，修复误差未改善。不得自动移除。 |

[本机实测和失败样本](validation.md)仅基于一张实拍及其变体。模型授权范围和跨机型表现未核实。全程 CPU。
