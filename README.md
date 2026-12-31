# PhotoWorkflow

[![CI](https://github.com/XiaMooo/PhotoWorkflow/actions/workflows/ci.yml/badge.svg)](https://github.com/XiaMooo/PhotoWorkflow/actions/workflows/ci.yml)

> **ONNX 权重可选**　安装无需权重。只准备所需功能的文件即可，运行 `photomasks verify` 查看 `available`。部分成功返回 2，请检查报告中的 `unavailable`。　PhotoMasks 的 21 个 ONNX 文件来自 Windows 版 Capture One 16.7.3.3328 的 `AIModels` 目录，未随源码或构建包分发。部分组件有开源上游，具体权重的许可需单独核实。见[模型来源、配置和许可核对](PhotoMasks/MODELS.md)。

## 从 GitHub 安装

```sh
git clone --recurse-submodules https://github.com/XiaMooo/PhotoWorkflow.git
cd PhotoWorkflow
# 已有工作区可用 git submodule update --init --recursive
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 3
ctest --test-dir build --output-on-failure
cmake --install build --prefix "$HOME/.local/opt/photo-workflow"
export PATH="$HOME/.local/opt/photo-workflow/bin:$PATH"
```

Arch Linux x86_64 系统依赖包括 cmake、make、gcc、pkgconf、libraw、lcms2、libtiff、json-c、openssl、zlib、opencv 5、onnxruntime-cpu、nlohmann-json 和 perl-image-exiftool。离线测试使用 Node.js 22.15+。SpektraLab 单独按 [Arch 安装说明](SpektraLab/desktop/ARCH-LOCAL.md) 构建。LightCraft 和 PhotoCraft 需独立安装。

- [SpektraLab fork](https://github.com/XiaMooo/SpektraLab/tree/local/arch-mcp) 使用 Git submodule 锁定提交。更新时先在 fork 上传新版本，再在主仓库提交 `git add SpektraLab` 的变动。
- 公开仓库不含照片、模型权重、专有 LUT 或提取工具。蒙版推理需自行提供有权使用的模型，在安装目录的 `photomasks/AIModels` 下按 manifest.json 布局放置，或设置 `C1_MODELS`。用 `photomasks verify` 检查。RawClassic 的 CC / NC 渲染需自行提供兼容的 `rawclassic/stages/decoded/manifest.json`（相对于安装目录） 与表文件，格式由 [加载器](RawClassic/stages/decoded.hpp) 定义。缺少这些数据时仍可构建 CLI、处理现有蒙版和使用 SpektraLab。
- 将 [skills](skills/) 下的四个目录安装到 `~/.codex/skills/`，保留已有配置。示例工作区为 `~/Desktop/Work/PhotoWorkflow`，其他路径请按实际位置替换。
- GitHub Actions 测试两套原生 CLI、合成蒙版、离线编辑器协议和固定版本的 SpektraLab 桌面参数、历史及 MCP。CI 仅模拟 Tauri 的授权状态接口，使用真实 Node MCP 服务和 Unix socket。构建产物包含两个 CLI、study、模型清单及许可与来源说明。解压后将 rawclassic/stages 链接至本地 RawClassic/stages，设置 C1_MODELS，使用与构建环境兼容的 Arch 系统库。真实 RAW、权重推理、GPU 和可见窗口需另行验证。


从 Codex 的 `$photo-workflow` 进入完整流程。保留原片，选择一条显影路线，输出 16 位 TIFF，再通过可见的 LightCraft MCP 调色。比较时分别从同一份 RAW 开始。

- [RawClassic](RawClassic/branches/README.md) 提供 CC 和 NC 分色。默认由 LightCraft 进行镜头校正。
- [SpektraLab](SpektraLab/) 提供胶卷和相纸模拟。默认在上游校正镜头，已执行后下游跳过。
- [PhotoMasks](PhotoMasks/README.md) 提供独立的 ONNX 推理环境、模型和蒙版接口。按需调用 `$photo-masks`，详见[导入说明](PhotoMasks/references/editors.md)。

每条路线最多校正一次。CMake 构建三个 CLI 和内部渲染器。SpektraLab 保留自己的 Git 仓库与构建方式。模型权重仅在本机使用。

## 本机终端

**RawClassic 的 CC 和 NC 都必须显式指定一次 `--dr 100`、`--dr 200` 或 `--dr 400`。** 没有默认档，不支持 `auto`。要复现旧版结果，请在旧命令中加 `--dr 100`。DR 选择同一风格的 ST2 曲线和 ST3 色表，ST1 不随 DR 改变。`--ev` 独立控制 S4 之前的线性增益，省略时为 0。切换 DR 不会自动扣减曝光，也不能恢复拍摄时已截断的高光。可从标准输出 JSON 和任务内的 `RawClassic-cc/handoff.json` 或 `RawClassic-nc/handoff.json` 核对 `dr`、`ev`。

安装目录的 bin 下有三个入口，保留整个安装目录结构。输入和输出路径可用绝对或相对路径，输出用新目录。显影示例保留原片副本及交接记录，源文件不变。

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

rank 的排序保存在输出目录 report.json。点选坐标需按实际 sRGB 预览填写。photomasks 的 import-lc、import-pc、import-alpha 会调用可见编辑器 MCP，先核对选片、几何、已有编辑及蒙版。SpektraLab 和 LightCraft 保留原桌面工作流。RawClassic 自动记录镜头校正交给 LightCraft，明确关闭时传 --no-lens。

## 构建和验证

三个 CLI 使用 C++20。RawClassic 调用同目录的 study 渲染器和系统 exiftool。PhotoMasks 使用 ONNX Runtime 和 OpenCV 5。`photo-handoff check` 只读检查 TIFF 和可选的光学设置。`photo-handoff film` 和 `photo-handoff light` 会通过 MCP 操作桌面，详见[交接与扫描](RawClassic/branches/README.md)。

在 Arch x86_64 开发机上也可用 `./build-cli.sh`。它调用 CMake，将固定版本的 nlohmann-json 和 ONNX Runtime CPU 安装到本地构建缓存，需要 curl 和 bsdtar。默认把运行库与工具一起装到 ~/.local/opt/photo-workflow-cli，连接工作区的 PhotoMasks/AIModels 与 RawClassic/stages，入口位于 ~/.local/bin，保留上次安装。使用系统依赖时设 `SYSTEM_DEPS=1`。仅生成安装树用 `./build-cli.sh stage`。CMake 默认先找系统依赖，缺失时可复用已准备好的 .native/deps/usr 缓存。仅允许系统依赖时传入 `-DSYSTEM_DEPS=ON`。使用缓存中的运行库时默认一并安装。所有安装方式和 CI 包均不分发模型或色表。

CTest 使用合成图与隔离的模拟编辑器，覆盖模型缺失、蒙版、冲突、扫描、DR 和校正路由。安装本机开发版后，`bash native/smoke.sh` 可使用现有私人样片、参考图、模型和色表进行回归，另需 jq 和 ImageMagick。结果在 .native/smoke.* 目录。

mask 默认使用 ORT CPU，--backend opencv 仅覆盖八个基础选区。--feather 为模型网格上的高斯半径，0 关闭附加模糊。calibrate 仅用于研究相对响应。

## 许可

主仓库原创代码和文档采用 [MIT](LICENSE)。SpektraLab 子模块、第三方组件及数据按各自条款使用，详见[第三方声明](THIRD_PARTY_NOTICES.md)与[模型参数比对](PhotoMasks/MODELS.md)。RawClassic 的显影代码已公开，原始 LUT、解码表和曲线数据未包含在内。
