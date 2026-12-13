# fcitx5-windEar

WindEar 的 fcitx5 上屏插件。监听 `$XDG_RUNTIME_DIR/windEar/plugin.sock`：

- `START` 时记录当前输入上下文的 UUID
- `COMMIT <text>` 时校验仍是同一个且仍有焦点的输入上下文，再调用
  `InputContext::commitString()`
- 焦点或输入框变化时返回 `FAIL focus-changed`，由 daemon 丢弃文本

daemon 在 **[windEard](https://github.com/cvuuhk/windEard)**。模型由 windEard 管理，详见 windEard README 的「模型」一节。

## 构建

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_LIBDIR=lib64
cmake --build build -j
sudo cmake --install build --prefix /usr
```

装完重载 fcitx5：

```sh
fcitx5 -r
fcitx5-diagnose | grep -i windEar
```

## 协议

- `START` → `OK` / `FAIL no-focus`
- `COMMIT <text>` → `OK` / `FAIL not-armed` / `FAIL focus-changed` / `FAIL ...`
- `DISARM` → `OK`
- `PROBE` → `OK` / `FAIL no-input-context`
- `PING` → `PONG`

## License

MIT
