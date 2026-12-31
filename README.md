# PhotoWorkflow

[![CI](https://github.com/XiaMooo/PhotoWorkflow/actions/workflows/ci.yml/badge.svg)](https://github.com/XiaMooo/PhotoWorkflow/actions/workflows/ci.yml)

> **ONNX 权重可选**　安装无需权重。只准备所需功能的文件即可，运行 `photomasks verify` 查看 `available`。部分成功返回 2，请检查报告中的 `unavailable`。　PhotoMasks 的 21 个 ONNX 文件来自 Windows 版 Capture One 16.7.3.3328 的 `AIModels` 目录，未随源码或构建包分发。部分组件有开源上游，具体权重的许可需单独核实。见[模型来源、配置和许可核对](PhotoMasks/MODELS.md)。

## 从 GitHub 安装

```sh
git clone --recurse-submodules https://github.com/XiaMooo/PhotoWorkflow.git
cd PhotoWorkflow
# 已有工作区可用 git submodule update --init --recursive
SYSTEM_DEPS=1 ./build-cli.sh
```

Arch Linux x86_64 系统依赖包括 gcc、pkgconf、libraw、lcms2、libtiff、json-c、openssl、zlib、opencv 5、onnxruntime-cpu、nlohmann-json 和 perl-image-exiftool。SpektraLab 单独按 [Arch 安装说明](SpektraLab/desktop/ARCH-LOCAL.md) 构建。LightCraft 和 PhotoCraft 需独立安装。

- [SpektraLab fork](https://github.com/XiaMooo/SpektraLab/tree/local/arch-mcp) 使用 Git submodule 锁定提交。更新时先在 fork 上传新版本，再在主仓库提交 `git add SpektraLab` 的变动。
- 公开仓库不含照片、模型权重、专有 LUT 或提取工具。蒙版推理需自行提供有权使用的模型，在 `PhotoMasks/AIModels` 下按 manifest.json 布局放置，或设置 `C1_MODELS`。用 `photomasks verify` 检查。RawClassic 的 CC / NC 渲染需自行提供兼容的 `RawClassic/stages/decoded/manifest.json` 与表文件，格式由 [加载器](RawClassic/stages/decoded.hpp) 定义。缺少这些数据时仍可构建 CLI、处理现有蒙版和使用 SpektraLab。
- 将 [skills](skills/) 下的四个目录安装到 `~/.codex/skills/`，保留已有配置。示例工作区为 `~/Desktop/Work/PhotoWorkflow`，其他路径请按实际位置替换。
- GitHub Actions 测试两套原生 CLI、合成蒙版、离线编辑器协议和固定版本的 SpektraLab 桌面参数、历史及 MCP。CI 仅模拟 Tauri 的授权状态接口，使用真实 Node MCP 服务和 Unix socket。构建产物包含两个 CLI、study、模型清单及许可与来源说明。解压后将 rawclassic/stages 链接至本地 RawClassic/stages，设置 C1_MODELS，使用与构建环境兼容的 Arch 系统库。真实 RAW、权重推理、GPU 和可见窗口需另行验证。


从 Codex 的 `$photo-workflow` 进入完整流程。保留原片，选择一条显影路线，输出 16 位 TIFF，再通过可见的 LightCraft MCP 调色。比较时分别从同一份 RAW 开始。

- [RawClassic](RawClassic/branches/README.md) 提供 CC 和 NC 分色。默认由 LightCraft 进行镜头校正。
- [SpektraLab](SpektraLab/) 提供胶卷和相纸模拟。默认在上游校正镜头，已执行后下游跳过。
- [PhotoMasks](PhotoMasks/README.md) 提供独立的 ONNX 推理环境、模型和蒙版接口。按需调用 `$photo-masks`，详见[导入说明](PhotoMasks/references/editors.md)。

每条路线最多校正一次。三个项目保留各自的构建方式，SpektraLab 保留自己的 Git 仓库。模型权重仅在本机使用。

## 本机终端

**RawClassic 的 CC 和 NC 都必须显式指定一次 `--dr 100`、`--dr 200` 或 `--dr 400`。** 没有默认档，不支持 `auto`。要复现旧版结果，请在旧命令中加 `--dr 100`。DR 选择同一风格的 ST2 曲线和 ST3 色表，ST1 不随 DR 改变。`--ev` 独立控制 S4 之前的线性增益，省略时为 0。切换 DR 不会自动扣减曝光，也不能恢复拍摄时已截断的高光。可从标准输出 JSON 和任务内的 `RawClassic-cc/handoff.json` 或 `RawClassic-nc/handoff.json` 核对 `dr`、`ev`。

两个可执行入口安装于 ~/.local/bin，直接调用，无需激活 Python 环境。输入和输出路径可用绝对或相对路径，输出用新目录。显影示例保留原片副本及交接记录，源文件不变。

```sh
rawclassic DSC00593.ARW nc --dr 200 --ev 0 -o ./job-nc-200
rawclassic DSC00593.ARW nc --dr 100 --ev 0.67 -o ./job-nc-100
rawclassic DSC00593.ARW cc --dr 400 -o ./job-cc
photomasks verify
photomasks mask preview.jpg ./parts skin hair subject --feather 1.25
photomasks mask preview.jpg ./parts-dnn skin subject --backend opencv
photomasks face preview.jpg ./face
photomasks point preview.jpg ./point --point 210 140 1 --point 10 10 0
photomasks pack preview.jpg ./combined ./face ./point
photomasks rank preview.jpg ./ranking --compare a.jpg b.jpg
```

rank 的排序保存在输出目录 report.json。点选坐标需按实际 sRGB 预览填写。仅 import-lc、import-pc 会调用可见编辑器 MCP，先核对选片、几何、已有编辑及蒙版。SpektraLab 和 LightCraft 保留原桌面工作流。RawClassic 自动记录镜头校正交给 LightCraft，明确关闭时传 --no-lens。

两个入口均为 C++20 ELF，构建与运行无需 Python。RawClassic 调用同目录的原生 study 渲染器及系统 exiftool 写入和验证 EXIF。PhotoMasks 通过 ONNX Runtime C++ API 推理，用系统 OpenCV 5 处理图像。权重和色表由安装目录软链接到本工作区，勿单独搬动可执行文件。

运行 `./build-cli.sh` 重建并安装到 ~/.local/opt/photo-workflow-cli，保留上次版本，备份路径见脚本输出。只编译用 `./build-cli.sh stage`。依赖 g++、pkg-config、libraw、lcms2、libtiff、json-c、libcrypto、zlib、opencv5、curl、bsdtar、exiftool。native/deps.sh 将固定版本的 Arch x86_64 依赖下载到 .native/ 并校验 SHA-256。随 CLI 安装 ONNX Runtime CPU 1.32.0，不改系统 Python 或 pacman 包。系统 OpenCV 升级 ABI 后需重建。

开发回归用 `native/smoke.sh`，需要现有的两套 Python 测试环境、旧版参考图与本机样片。输出保留在脚本打印的 .native/smoke.* 下。编辑器测试仅使用隔离的模拟 MCP，不修改桌面。像素对比请看灰度与选区重合率，OpenCV 的羽化、仿射采样和多边形描边会令边界与旧版略有区别。calibrate 只用于研究相对响应，不能自动修正照片角度或曝光。

mask 默认使用 ORT CPU，--backend opencv 使用系统 OpenCV 的 CPU DNN，仅覆盖八个基础选区。--feather 为模型网格上的高斯半径，0 关闭附加模糊。其他模型继续走 ORT。基准脚本为 PhotoMasks/scripts/bench_backends.py，在 PhotoMasks 下用 .venv/bin/python 运行。

## 许可

主仓库原创代码和文档采用 [MIT](LICENSE)。SpektraLab 子模块、第三方组件及数据按各自条款使用，详见[第三方声明](THIRD_PARTY_NOTICES.md)与[模型参数比对](PhotoMasks/MODELS.md)。RawClassic 的显影代码已公开，原始 LUT、解码表和曲线数据未包含在内。
