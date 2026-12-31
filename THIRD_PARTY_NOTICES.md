# 第三方组件与数据声明

[MIT 许可证](LICENSE) 适用于 PhotoWorkflow 主仓库作者有权授权的原创代码和文档。第三方组件、资料及其衍生物保留各自的许可与署名。此文件记录依赖和参考来源，不代表任何产品厂商背书。

## SpektraLab

本项目通过 Git submodule 引用 [SpektraLab fork](https://github.com/XiaMooo/SpektraLab/tree/local/arch-mcp)。依照[本次固定版本的许可说明](https://github.com/XiaMooo/SpektraLab/blob/76f1b96bbded8b58952d58ec48c631d2fd204ecc/README.md#credits-and-licence)，应用与引擎为 GPL-3.0-or-later，胶片和相纸配置及印放 LUT 为 CC BY-SA 4.0，metal-cpp 为 Apache-2.0。详见子模块的 [license 目录](https://github.com/XiaMooo/SpektraLab/tree/76f1b96bbded8b58952d58ec48c631d2fd204ecc/license)。主仓库的 MIT 授权不改变这些条款。

## RawClassic

本仓库提供 [RAW 显影](RawClassic/precurve/study.cpp)、[S4 预曲线](RawClassic/stages/s4.hpp)、[表加载](RawClassic/stages/decoded.hpp)和[插值算法](RawClassic/stages/stage16.hpp)。用于本机测试的 Capture One CC / NC 原始配置、解码后的三维色表、曲线数据与对应数据清单均不随 Git、Git LFS 或 CI 构建包分发。它们与 SpektraLab 的印放 LUT 分属不同来源。

要执行 RawClassic 渲染，需要自行提供有权使用的兼容数据，放在 `RawClassic/stages/decoded/`。清单文件名为 `manifest.json`，每种风格共用一张 ST1，另需选定档位的 ST2_D{DR} 和 ST3_D{DR}。DR 取 100、200 或 400。格式及命名见加载器。缺少这些文件时仍能编译，无法完成 CC / NC 渲染。此处没有授予第三方数据的提取、使用或再分发权。

## PhotoMasks

[模型清单](PhotoMasks/manifest.json) 仅列出 Capture One Windows 16.7.3.3328 随附文件的摘要及接口信息。仓库和 CI 包不分发这些权重，使用者按功能自行提供有权使用的文件。项目未将这些权重重新许可为 MIT。[来源与数值比对](PhotoMasks/MODELS.md) 列出了 MediaPipe、EfficientSAM、U²-Net、RetinaFace 等线索和实测范围。上游项目的代码许可不单独证明某个转换或微调版本可再分发。

## 外部运行依赖

原生工具使用 [LibRaw](https://www.libraw.org/)、[Little CMS](https://github.com/mm2/Little-CMS)、[LibTIFF](https://libtiff.gitlab.io/libtiff/)、[json-c](https://github.com/json-c/json-c)、[nlohmann/json](https://github.com/nlohmann/json/blob/develop/LICENSE.MIT)、[OpenCV](https://github.com/opencv/opencv)、[ONNX Runtime](https://github.com/microsoft/onnxruntime)、[OpenSSL](https://github.com/openssl/openssl)、[zlib](https://zlib.net/) 及 [ExifTool](https://exiftool.org/)。LightCraft 和 PhotoCraft 需单独安装。请保留实际使用版本要求的许可证、署名及第三方声明。CI 包使用系统动态库，不包含编辑器、模型或第三方动态库。
