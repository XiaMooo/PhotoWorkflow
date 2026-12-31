# PhotoMasks 模型来源与许可核对

> **本仓库、Git LFS 和 CI 构建包均不提供 ONNX 权重。** 当前 [清单](manifest.json) 以 Windows 版 Capture One 16.7.3.3328 随附的 21 个 ONNX 文件为基准，共 911,363,086 字节。逐文件 SHA-256 已与该版本安装目录核对。清单记录兼容性，不授予使用或再分发权限。

## 已有兼容模型时

参考安装位置为 `C:\Program Files\Capture One\Capture One\AIModels`。只使用你有权以这种方式使用的文件。Linux 可直接指向已挂载的只读目录，无需把模型复制到工作区。

```sh
export C1_MODELS="/path/to/Capture One/AIModels"
photomasks verify
```

目录下应有 `Common/` 和 `DirectML/`。也可使用工作区的 `PhotoMasks/AIModels/`。完整校验检查全部 21 个文件，每次推理只校验实际使用的文件。例如 `mask ... skin` 只需 `Common/PeopleMasking/skinMasking.onnx`。版本、量化或导出方式变化都可能改变哈希。不要通过替换哈希或重命名绕过兼容性检查。已有蒙版的打包和编辑器导入无需权重。

## 哪些可能来自开源项目

下表列出的许可来自该版本安装目录 `Credits.txt` 的组件条目。行号针对本次核对的英文文件。Capture One 随附的 `Capture One Software License Agreement.rtf` 在 Third-party Software 段中指向第三方许可及致谢。ONNX 元数据中没有找到明确的逐文件许可声明。表中模型与组件的对应关系来自本项目的比对，不代表厂商逐文件确认。

| 本地模型，含变体 | 文件数 | 组件线索与证据 |
|---|---:|---|
| faceMesh | 1 | MediaPipe FaceMesh-V2，Apache-2.0，第 1140 行。与 [Google Face Landmarker](https://developers.google.com/edge/mediapipe/solutions/vision/face_landmarker) 的大型参数高度吻合，详见下文。 |
| skinMasking、skinMaskingFP16 | 2 | MediaPipe Multiclass Segmentation，Apache-2.0，第 1347 行。类别和网络结构提供线索。[公开模型](https://developers.google.com/edge/mediapipe/solutions/vision/image_segmenter) 输入为 256²，本地为 512²。 |
| eSamEncoderPreUInt8、eSamEncoderPreFP16、eSamDecoder | 3 | [EfficientSAM](https://github.com/yformer/EfficientSAM)，Apache-2.0，第 1988 行。可见图像、提示编码器和掩码解码器。抽查的官方 ViT-T 解码器与本地参数不同。 |
| subjectMasking、subjectMaskingFP16 | 2 | [U²-Net](https://github.com/xuebinqin/U-2-Net)，Apache-2.0，第 2592 行。stage1/rebnconvin、side1 和七路输出与此架构吻合。 |
| faceDetection、FaceDetectionFP16 | 2 | [RetinaFace](https://github.com/serengil/retinaface)，MIT，第 3466 行。FPN、SSH、分类、框和五点输出支持这一判断。具体实现及预训练权重未核实。 |
| similarity、similarityFP16 | 2 | EfficientNet-B0，Apache-2.0，第 710 行。block1a 和 1280 维池化特征支持这一推测。 |
| faceParsingFP16 | 1 | RoI Tanh-polar transformer network，MIT，第 1962 行。仅有用途线索，未确认对应关系。 |
| MatchLookBrightness、MatchLookBw、MatchLookColor、MatchLookExp | 4 | Vision Transformer，Apache-2.0，第 2798 行。可见 patch_embed、cls_token、pos_embed，无法据此确定训练来源。 |
| beautyMarks、blemishRemoval、dust、autoRotation | 4 | 未找到可逐项确认的模型来源或权重许可。 |

## 数值差异

各项都以本机清单中的 SHA-256 定位文件。只报告聚合统计，不发布参数值。下表的 MAE、RMSE 和最大绝对差按所有配对元素汇总，先转为 FP64 再求差，未对各层单独归一化。它们衡量参数差异，不能据此推断选区质量或图像误差。

| 本地文件与上游参考 | 对比范围 | MAE | RMSE | 最大绝对差 |
|---|---|---:|---:|---:|
| faceMesh 与 Google Face Landmarker v1 | 53 个大张量，1,168,794 个元素 | 0 | 0 | 0 |
| skinMasking 与 Google SelfieMulticlass v1 | 结构不同，未建立逐元素对应 | — | — | — |
| eSamDecoder 与 EfficientSAM ViT-T | 85 对同名同形张量，780,388 个元素 | 0.051493 | 0.081397 | 4.099650 |
| 同一解码器，扩大匹配范围 | 上述 85 对及 32 对 MatMul 权重，共 4,057,188 个元素 | 0.039947 | 0.060709 | 4.099650 |

- **FaceMesh** 的 53 个张量按下述方法命中后，本地 FP32 转 FP16 再回转也没有数值损失。零差只覆盖命中片段，未证明完整模型文件或推理结果相同。
- **皮肤分割** 的输入边长分别为 512 和 256。以分割头第 1 号卷积为例，统一到输出通道、输入通道、高、宽的顺序，本地为 64×64×3×3，公开版本为 32×32×1×1。0/105 是完整字节序列命中数，不代表所有元素都不同。
- **EfficientSAM** 的额外 32 对按同名 MatMul 节点对齐。取官方图中第二输入为 `onnx::MatMul_*` 初始化器的节点，沿本地图中对应第二输入回溯到 Transpose，将其权重按轴序 10 转置，确认形状一致后再比较。两图各有 4,059,620 个初始化器元素，扩大匹配后仍有 2,432 个元素未纳入。117 对均未通过默认 `allclose` 检查。不能仅由差异推断训练过程。
- 表内“上游参考”指用于复核的公开文件。除实测匹配的参数片段外，未确认厂商使用的原始检查点或训练数据。

## 参数比对记录

以下比对针对清单中的 Common 版本。参考文件均来自公开上游，未提交到本仓库。

- [Google Face Landmarker float16 v1](https://storage.googleapis.com/mediapipe-models/face_landmarker/face_landmarker/float16/1/face_landmarker.task) 中的 `face_landmarks_detector.tflite`，SHA-256 为 `c7d54204ce0448474c7f3fa9af494787c0965cbdd6f20fc72867e43046bd43d5`。53/53 个符合条件的 ONNX 张量转换为 FP16 后均可在 TFLite 文件中找到完整字节序列，共 1,168,794 个元素。
- [Google SelfieMulticlass v1](https://storage.googleapis.com/mediapipe-models/image_segmenter/selfie_multiclass_256x256/float32/1/selfie_multiclass_256x256.tflite)，SHA-256 为 `c6748b1253a99067ef71f7e26ca71096cd449baefa8f101900ea23016507e0e0`。同样检查 skinMasking，FP32、FP16 均为 0/105。导出、算子融合或其他布局也可能导致不匹配。
- 两项均选取 ONNX 初始化器中至少 1024 个元素且标准差大于零的 FP32 张量。按小端、C 连续顺序搜索原排列，二维再试转置，四维再试轴序 0231、2310、1230。此方法不比较小型张量、图结构或所有预处理步骤。
- [EfficientSAM ViT-T 官方 ONNX 解码器](https://github.com/yformer/EfficientSAM/blob/d525f622e6f640acf5a0fc37c7ca1f243da5bde0/weights/efficient_sam_vitt_decoder.onnx)，SHA-256 为 `a62f8fa5ea080447c0689418d69e58f1e83e0b7adf9c142e2bd9bcc8045c0b11`。用 ONNX 读取初始化器，移除名称开头的 `model.`，按同名同形状配对。85 对中没有一对通过 NumPy 默认 `allclose`。此结论仅针对这一版解码器。

## 分发前检查

开源代码、原始预训练权重、转换后的 ONNX 和微调权重可能分别适用不同条款。公开发布前应核实具体权重的来源、许可范围、署名和 NOTICE 要求，并核实转换与再分发条件。优先从有明确许可的上游原件独立构建，单独记录版本、校验值和转换方法，再验证输入输出、精度及蒙版边缘。当前尚未确认这 21 个安装包文件各自的再分发许可，请勿将它们提交至 Git、LFS 或 Release。
