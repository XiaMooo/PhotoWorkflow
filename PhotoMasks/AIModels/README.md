# PhotoMasks 可选权重

只准备需要的功能即可。没有权重也能打包和导入已有蒙版。查看本机缺哪些文件时，在本目录运行已安装的 `photomasks verify --root .`。使用解压后的 Linux 构建包时，在本目录运行 `../photomasks verify --root .`。

- `available` 列出权重就绪的功能，`missing` 列出缺失路径，`invalid` 列出损坏或校验不匹配的文件。
- 参考文件来自 Windows 版 Capture One 16.7.3.3328 的 `C:\Program Files\Capture One\Capture One\AIModels`。如有权使用，可保留下表的相对路径放在此处，或将环境变量 `C1_MODELS` 指向已有的 AIModels 目录。
- [完整清单](../manifest.json) 给出 SHA-256。下表中的开源项目仅提供来源线索，公开版本可能有不同的参数、格式或接口，改名不能直接替换。未确认这些安装包权重的再分发许可，请勿提交权重。
- [来源、许可证与数值比对](https://github.com/XiaMooo/PhotoWorkflow/blob/main/PhotoMasks/MODELS.md) 也随包提供，位于包根目录的 `PhotoMasks/MODELS.md`。

## CLI 按需加载的文件

同一功能列出的文件需要一起提供。普通 `mask face` 只使用人物模型，独立的 `face` 命令用于眼唇细分。

| 功能 | 相对于本目录的文件 | 可能来源或架构 |
| --- | --- | --- |
| 人物、皮肤、脸、身体、头发、衣服 | `Common/PeopleMasking/skinMasking.onnx` | [MediaPipe 多类分割](https://developers.google.com/edge/mediapipe/solutions/vision/image_segmenter)，输入尺寸与公开版不同 |
| 主体、背景 | `Common/SubjectMasking/subjectMasking.onnx` | [U²-Net](https://github.com/xuebinqin/U-2-Net) |
| 眼唇细分，检测人脸 | `Common/FaceDetection/faceDetection.onnx` | [RetinaFace](https://github.com/serengil/retinaface) |
| 眼唇细分，定位关键点 | `Common/FaceMesh/faceMesh.onnx` | [MediaPipe Face Landmarker](https://developers.google.com/edge/mediapipe/solutions/vision/face_landmarker)，部分参数吻合 |
| 眼唇细分附加选项 `--parse` | `DirectML/faceParsingFP16.onnx` | RoI Tanh-polar，仅用途线索 |
| 点选，编码器 | `Common/SamEncoder/eSamEncoderPreUInt8.onnx` | [EfficientSAM](https://github.com/yformer/EfficientSAM) |
| 点选，解码器 | `Common/SamDecoder/eSamDecoder.onnx` | EfficientSAM，参数与抽查的公开版不同 |
| 相似度排序 | `Common/Similarity/similarity.onnx` | EfficientNet-B0 |
| 校准，曝光 | `Common/MatchLook/MatchLookExp.onnx` | Vision Transformer，训练来源未知 |
| 校准，旋转 | `Common/Rotation/autoRotation.onnx` | 未确认 |

## 其余参考文件

下列文件列入完整快照校验 `verify --all`，当前 CLI 推理不依赖它们。缺少这些文件不影响上表功能。

| 文件 | 可能来源或架构 |
| --- | --- |
| `Common/BeautyMarks/beautyMarks.onnx` | 未确认 |
| `Common/BlemishRemoval/blemishRemoval.onnx` | 未确认 |
| `Common/DustRemoval/dust.onnx` | 未确认 |
| `Common/MatchLook/MatchLookBrightness.onnx` | Vision Transformer |
| `Common/MatchLook/MatchLookBw.onnx` | Vision Transformer |
| `Common/MatchLook/MatchLookColor.onnx` | Vision Transformer |
| `DirectML/FaceDetectionFP16.onnx` | RetinaFace |
| `DirectML/eSamEncoderPreFP16.onnx` | EfficientSAM |
| `DirectML/similarityFP16.onnx` | EfficientNet-B0 |
| `DirectML/skinMaskingFP16.onnx` | MediaPipe 多类分割 |
| `DirectML/subjectMaskingFP16.onnx` | U²-Net |
