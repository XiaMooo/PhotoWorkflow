# 本机操作

先查看已安装版本的帮助、MCP tools/list 和参数 schema。命令按需单独使用。RAW 和 TIFF 为已核实的绝对路径，OUT 为新建空目录。默认只用桌面 MCP 驱动照片操作。未注册原生工具时，可从终端用 stdio 客户端保持同一子进程，按行发送 JSON-RPC initialize、notifications/initialized、tools/list 和 tools/call。逐次检查 error、isError、refused 及业务返回值。不要为此修改全局配置。

## 连接与交接

- SpektraLab 未运行时启动 `spektralab`，等窗口就绪后再连接。LightCraft 未运行且任务进入调色阶段时，检查本机端口可用后用 `lightcraft --control 7980` 启动可见窗口，端口占用时选其他空闲端口。已有窗口优先通过其现有控制地址或 AI Agents 自动发现接入，保护用户当前图库和未保存工作，勿另起空白会话冒充原会话。
- 导出 TIFF 后先检查实际文件，再通过 LightCraft MCP 查询已有照片或按需 import，select_photos 选中母版，用 doc_inspect、query_photos 和 ui_inspect 复核选片及路径。调色后用 get_develop 和 ui_screenshot 验证，必要时 reveal_widget 展开对应控件。render_preview 可辅助检查画质。

## SpektraLab

本机桌面版在 Settings → Agents 启用后提供连接。用 `spektralab-cli status` 查状态。MCP 客户端通过 stdio 启动 `spektralab-cli mcp --connect` 强制接入窗口。裸 mcp 可能回退无头，明确无头用 `mcp --headless`。无头模式也可能共享持久编辑记录。

1. get_active 核对路径、未保存状态和冲突，get_edit 读参数，get_history 确认操作范围。跨照片或等待用户期间，写前再次确认目标。
2. create_checkpoint 加描述标签并保留返回 ID。用 get_schema 确认可写字段，edit_image 只提交必要差异，按需 process_image、measure_latitude、place_scene、preview_image。读回设置并核实窗口已变化。导出用 export_image。
3. 用户明确要撤回人的操作时，先查看共享历史，区分目标操作和之后应保留的修改。可用 undo、redo，或在 schema 支持时按字段选择性撤回。恢复检查点用 restore_checkpoint，核对同一路径。reset_edit 会重置设置。历史和检查点有容量与会话限制，跨重载或退出不要依赖它们。
4. 冲突时先保存可读取的双方差异。仅在改动互不重叠且意图明确时用 resolve_conflict 合并。重叠项请用户决定保留哪一版，未经同意不丢弃、重载或强制覆盖。

## LightCraft

自动发现已开放的窗口可尝试  `lightcraft-cli mcp --when-closed error`，确认 Settings → AI Agents 已允许，并核对 doc_inspect、活动照片及路径。已有本机控制端口时也可用 `lightcraft-cli mcp --connect 127.0.0.1:7980`，以实际地址为准。按 tools/list 使用 list_controls、get_develop、set_develop、render_preview。若提示缺少 AI-MCP 标志或设置，保持严格连接，改查已有控制端口。不要移除 --when-closed error 后裸连。显式 --connect 即使未连上也可能列出工具，必须实际调用 doc_inspect 确认成功。禁止附加 FILES、--library、--demo 或 --headless 到可见会话。

检查 result.optics。lens_profile 为 false 时，profile_distortion 和 profile_vignetting 即使为 100 也不表示开启。去边色相区间同理，须看实际 amount。检查脚本还接受直接保存的 optics 对象。请将设置与对应照片路径配对，脚本不验证二者关联。

## 两种模式都要留意

MCP 中同样检查镜头匹配与 decode.lensCorrection。process_image 会重新测量印放并重置黄、品红偏移，已有手工配光时谨慎。使用 place_scene 调整场景放置，区分 Film Exposure 与后期曝光。

## 仅用户明确选择无头或纯 CLI 时

纯 CLI 检查与导出示例

```bash
spektralab-cli info "$RAW"
spektralab-cli get "$RAW"
spektralab-cli schema
spektralab-cli stocks
spektralab-cli recipes
spektralab-cli latitude "$RAW"
spektralab-cli preview "$RAW" -o "$OUT/preview.jpg" --long-edge 1600
spektralab-cli export "$RAW" --recipe 'TIFF 16-bit — ProPhoto' --to "$OUT"
```

- info 的 metadata.lens_correction 是能力探测。核对 profile、distortion、tca、vignetting、focus_distance_assumed 和 reason。探测的 applied 与实际渲染可能不同。用 get 的 decode.lensCorrection 核对请求状态，再查渲染证据。导出检查 ok、outcome 和 files 中的实际路径。
- 确认符合条件且获准编辑后，可分别用 `spektralab-cli edit "$RAW" --patch '{"decode":{"lensCorrection":true}}'` 或 `--patch '{"params":{"grainActive":false}}'`。只更改目标字段。
- `spektralab-cli process "$RAW"` 会重新测量印放并重置黄、品红偏移。已有手工配光时谨慎。场景放置用 `spektralab-cli place "$RAW" --highlight "$H" --shadow "$S"`，H、S 来自该照片的测量与意图。
- GUI 的 Film Exposure 总量涉及自动基线与补偿。不要把绝对读数直接写进 params.exposureCompensationEV，也不要用后期 adjustments.exposure 代替。缺少等效可写字段时说明差异。

仅测试新导入默认值时使用以下命令，结果不能代替当前窗口或已有图库设置。指定 --library 会持久化修改。

```bash
lightcraft-cli run --import "$TIFF" develop.get > "$OUT/import-defaults.json"
```
