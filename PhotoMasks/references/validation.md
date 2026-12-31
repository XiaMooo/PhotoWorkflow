# 本机验证记录

2026-12-31，PhotoMasks/.venv，ORT 1.32.0，CPUExecutionProvider，新增脚本用 4 个推理线程。唯一本地实拍为 fixtures/neutral.jpg，2400×3598。没有人工标注，所有 IoU 都衡量一致性。没有测编辑器导入或修改桌面。README 的 replay 命令会另建目录。以下路径相对于项目 experiments/。

## 归档与基线

archive.py --verify 通过 21 项。first/base 用 scripts/masks.py 重跑 skin subject face hair body person clothes background，smoke 的 skin、subject 灰度与 alpha 共四张 PNG 均 cmp 相同。final-face、point、final-study 的 report.json 汇总覆盖 21 个文件，记录实际参数、SHA-256、模型签名、输入范围、输出范围、每次推理耗时。scripts/test_detail.py 检查坐标、提示点、候选拒绝、格点解码和本机产物，含三组 alpha 与灰度一致性。

## 人脸

- 缩长边到 640，本例 427×640，右下补黑，RGB 0–1 NCHW。步长 8/16/32 分别配 16、32 / 64、128 / 256、512 两档锚框。中心及五点用 0.1 偏移，宽高用 exp(0.2×输出)，按有效宽高回投。阈值 0.8，NMS IoU 0.4。BGR 减均值曾只得到 0.189 的眼镜误检，RGB 0–1 得 0.99984。框约 (350,598)–(1667,2200)。
- 按眼轴、框中心和 1.45 倍长边取 256 正方形，RGB 0–1 NCHW。478×3 中取 xy，按 mesh_to_image 映射到原图，保留眼裂和唇外缘，扣掉口腔。final-face/outline.png 可看双眼和嘴角偏差。覆盖率 0.252% 和 0.458%。遮挡时勿强行使用。400×600 缩图检出 1，左右镜像拼接检出 2，遮眼、灰色空图与背景局部均为 0。遮眼漏检。
- first/ 下 grid、tight、contrast、smooth、aa、fusion 留有试验。直接裁切 513 易漏掉眼唇。最终用双眼中心至嘴角中点的 35% 位置，边长 2.75 倍瞳距，先采样 2048 再降到 513，模糊半径 0.8，BGR 减 [104,117,123] 除 58，NCHW。对镜像 logits 翻回并交换假设左右类 2/3、4/5 后相加，argmax 再用逆矩阵最近邻回投。看 final-face/aligned-classes.png 与 aligned.png。假设眼 4+5、唇 7+9，与网格 IoU 分别 0.790、0.438。眉毛和下唇缺失，类别含义与预处理均未定案。

## eSAM

编码器 HWC float32 RGB 0–255，直接拉伸至 1024²，图内已有归一化。解码器 orig_im_size=[高,宽]，点为原图 xy，图内分别缩放至 1024。80 个位置填 -1，Slice 只取前 6 个。三路 logits 双线性回投后以 0 为界。剔除违反提示的结果再按预测分数取最大，分数可能超过 1。

live/ 首轮 (1100,1400) 正点取候选 2，覆盖 74.57%。加 (1100,3000) 负点后只有候选 0 通过，覆盖 24.51%，与 point/ 独立调用 PNG 相同。只给负点被拒绝，正负互换也未找到合格候选。一次编码 2232 ms，三次解码 24–29 ms，不含模型加载、回投和写盘。final-study/ 将图和坐标减半到 1200×1799 后重跑，两张回投掩码 IoU 0.99916。

## 选片、调色与局部修复

- rank/ 的 224 NHWC RGB 0–255 特征余弦排序为原片 1.000、400 宽 JPEG 0.996、中心小裁片 0.080。final-study/ 中镜像 0.978，灰图 −0.199。没有质量分或去重阈值。autoRotation 用 512 灰度图旋转后中心裁 384，NHWC 0–1，−10/−5/0/5/10 度的峰值索引为 5/6/9/13/13，不能直接用于校平。
- MatchLook 四路 RGB 0–1 NCHW，在缩图后转线性光分别乘 0.5、1、2 再编码。Brightness[0] 为 0.746/0.837/0.909，Exp[0] 为 0.463/0.507/0.593，Color[0] 为 0.469/0.543/0.653。线性 RGB 增益 [0.8,1,1.25]、原图、[1.25,1,0.8] 下 Exp[1] 为 0.460/0.489/0.519。完整向量含 Bw 见 match。增益只是冷暖扰动，不等同相机色温。禁止将输出直接写成滑杆值。
- 278 中心块加半径 5 深色圆点，blemishRemoval 输出与去掉四边各 32 像素的 214 真值对齐。半径 8 内 RGB 平均绝对误差原为 42.62，输入 0–255 与 0–1 后分别 42.71、42.88，未修复。clean、dirty 和两档结果 PNG 保留供检查。
- beautyMarks 与 dust 对 416 NCHW RGB 0–255 用步长 8/16/32 网格加 xy 偏移，取末两项乘积峰值。三处人工点 (139,139)、(70,91)、(180,203) 回投误差均低于 2 像素。beautyMarks 分数 0.596/0.559/0.148，dust 均低于 0.009。真实灰尘、痣和误检率未知，不自动修图。

## 加速

final-study/ 对照五组 Common 和 DirectML 文件，后者也运行于 CPU。eSAM 两版 embedding 余弦 0.99825，单次编码 2777 与 4239 ms，非基准测试。Linux 只有 Azure 与 CPU EP。final-gpu/mesh.log 中 OpenCV 5.1.0 识别 AMD Radeon 780M，要求 OpenCL 时提示新图引擎不支持，实际 target=0，两轮共 474 条算子分派均为 CPU。早期 gpu/bench.log 的 MatchLookExp 在 OpenCV 归一化处因 FP16/32 不匹配失败。保留 ORT CPU 默认值，GPU 未验收。
