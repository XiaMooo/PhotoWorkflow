# 可见 MCP 桥

先检查现有 PhotoCraft 实例。已有适用桥时复用其 PC_PORT 与 PC_TOKEN 文件路径。若有窗口但未提供桥，先查可连接的现有 MCP 会话，不能悄悄改成无头模式或关闭用户窗口。仅在需要新工作窗口且没有适用实例时，以下示例从一个专用工作文件夹启动。把目标副本和生成的蒙版放在该文件夹。不要把令牌写入工作区。

```sh
export PC_PORT=17984
export PC_TOKEN="$XDG_RUNTIME_DIR/photo-masks-pc/token"
install -d -m 700 "$XDG_RUNTIME_DIR/photo-masks-pc"
systemd-run --user --collect --unit=photo-masks-photocraft \
  --setenv=WAYLAND_DISPLAY="$WAYLAND_DISPLAY" --setenv=DISPLAY="$DISPLAY" \
  /usr/bin/photocraft --control "$PC_PORT" --control-token-file "$PC_TOKEN" \
  --automation-read-root "$WORK" --automation-write-root "$WORK"
```

WORK 使用绝对路径。通过 `photocraft-cli mcp --bridge "$PC_PORT" --control-token-file "$PC_TOKEN"` 连接当前窗口。调用 session_list 和 doc_inspect 核对活动路径与 revision。确认新路径未占用后，按需调用 doc_save，使用 photocraft-cli info 核对保存结果。
