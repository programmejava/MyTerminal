# MyTerminal 项目开发文档

## 1. 项目概述
**MyTerminal** 是一个基于 **GTK4 + Libadwaita** 的现代化多功能终端模拟器，专为嵌入式开发人员和网络工程师设计。它集成了串口通信 (Serial)、SSH 远程连接、网络调试 (TCP/UDP)、串口转发/共享、SFTP 文件管理以及数据可视化（示波器）等能力。

本项目旨在提供极致的用户体验（现代化 UI、低分辨率自适应）和强大的技术底层（高波特率支持、多路并发转发、SSH 隧道、多终端同步执行）。

### 1.1 核心能力一览
| 能力 | 说明 | 关键文件 |
|---|---|---|
| 串口通信 | libserialport，自定义波特率、RTS/CTS、DTR/DSR 流控 | `connection/serial_port.c` |
| SSH 终端 | libssh，密码/密钥认证、PTY、SSH 隧道 | `connection/ssh_client.c`, `connection/ssh_tunnel.c` |
| 网络串口转发 | 串口经 TCP/UDP 转发，一对多广播、客户端互通 (Hub) | `connection/net_server.c` |
| SFTP 文件管理 | SSH 会话基础上的远程文件浏览/上传/下载 | `sftp/sftp_client.c`, `ui/sftp_panel.c` |
| 多标签页 | 每个连接封装为 `TerminalTab`，支持分屏 | `ui/tab_manager.c`, `ui/split_container.c` |
| 多终端同步执行 | 一条命令同时发送到多个选中终端 | `ui/multi_exec_bar.c` |
| 数据示波器 | CSV 数据实时绘图 | `ui/widgets/serial_plotter.c` |
| 会话侧边栏 | 保存并快速重连常用会话 | `ui/session_sidebar.c` |
| 关键词告警 | 数据匹配关键词触发通知/声音/日志 | `ui/dialogs/keyword_dialog.c` |
| 国际化 | zh_CN / zh_TW / ja | `src/i18n.c`, `po/` |

---

## 2. 系统架构

项目采用模块化设计，主要分为以下几个层级：

### 2.1 UI 层 (User Interface)
基于 GTK4 和 Libadwaita 构建，强调现代感和易用性。
*   **主窗口 (`window.c`)**：管理应用生命周期、标签页管理器 (`TabManager`) 和顶部菜单栏。
*   **标签页系统 (`tab_manager.c`, `terminal_tab.c`)**：核心 UI 组件。每个连接（串口、SSH、网络）都封装为一个 `TerminalTab`，内部包含 VTE 终端控件和特定协议的逻辑。
*   **对话框系统 (`src/ui/dialogs/`)**：
    *   **设计重构**：为了更好的窗口管理和键盘支持，所有对话框（新建连接、设置等）均从 `AdwDialog` (Sheet 模式) 重构为独立的 `GtkWindow`。
    *   **交互优化**：实现了 **Enter** (确认) 和 **Esc** (关闭) 的全局快捷键支持。
    *   包含模块：`serial_dialog` (串口配置), `ssh_dialog` (SSH连接), `netserial_dialog` (网络串口), `forward_dialog` (转发设置), `settings_dialog` (外观设置), `keyword_dialog` (关键词告警), `alert_log_dialog` (警报日志), `tunnel_dialog` (SSH 隧道)。
*   **辅助面板**：
    *   `session_sidebar`：会话侧边栏，双击快速重连保存的会话。
    *   `sftp_panel`：SFTP 文件浏览器，支持上传/下载/远程管理。
    *   `multi_exec_bar`：多终端同步执行栏，向多个选中终端发送同一命令。
    *   `quick_command_bar`：快速命令栏，一键发送常用命令。
    *   `split_container`：终端分屏容器。

### 2.2 终端核心层 (Terminal Core)
位于 `src/terminal/`，是对 VTE (Virtual Terminal Emulator) 的封装和扩展。
*   **`TerminalTab` (基类)**：提供通用的终端功能（数据读写、复制粘贴、搜索、外观定制）。
    *   **本地回显 (Local Echo)**：实现了动态回显控制。对于串口（通常无回显）默认开启；对于 SSH（服务器回显）默认关闭，解决了“双重字符”问题。
*   **`SerialTerminal`**：继承自 `TerminalTab`，处理串口数据的读写和流控制。
*   **`SSHTerminal`**：集成 `libssh`，处理加密会话和 PTY 分配。
*   **`ServerTerminal`**：专为“网络串口转发”设计的终端，负责管理 TCP/UDP 服务端逻辑和多客户端广播。

### 2.3 连接层 (Connection Layer)
位于 `src/connection/`，负责底层的 I/O 操作。
*   **`SerialPort`**：基于 `libserialport`，支持跨平台串口枚举、配置（波特率、校验位等）和非阻塞读写。
    *   **高级特性**：支持自定义波特率（如 1,000,000+）和完整流控制 (RTS/CTS, DTR/DSR)。
*   **`NetServer`**：基于 GIO (`GSocketService`, `GSocketClient`) 的高性能网络服务器。
    *   **广播机制**：支持 UDP/TCP 的一对多广播模式。
    *   **Hub 模式**：实现了“客户端互通”功能，任一客户端发送的数据不仅发给服务器，还会被转发给所有其他连接的客户端，实现真正的共享终端。
*   **`SSHClient`**：封装 SSH 连接建立、认证（密码/密钥）和通道管理。

### 2.4 配置层 (Configuration)
位于 `src/config/`，管理用户偏好和连接模板。
*   使用 JSON 格式存储配置 (`app_config.c`)。
*   支持保存串口参数模板（波特率、数据位等）和终端外观（配色、字体）方案。
*   支持会话持久化 (`session_manager.c`)：保存已配置的串口/SSH/网络会话，供侧边栏快速重连。
*   支持关键词告警、日志保存路径、UI 语言等偏好设置。

### 2.5 国际化层 (i18n)
位于 `src/i18n.c` 与 `po/`。
*   基于 gettext，支持 **简体中文 (zh_CN)**、**繁体中文 (zh_TW)**、**日语 (ja)**。
*   根据系统 locale 自动选择语言，UI 语言偏好可在配置中覆盖。
*   AppImage 运行时通过 `MYTERMINAL_LOCALEDIR` 环境变量定位翻译目录。

---

## 3. 核心功能与开发细节

### 3.1 串口通信与自定义波特率
*   **开发挑战**：标准库通常仅支持标准波特率。
*   **解决方案**：利用 `libserialport` 和 Linux 底层 API，实现了对 **任意自定义波特率** 的支持。
*   **UI 实现**：将波特率选择框重构为 `GtkComboBoxText` (带 Entry)，允许通过下拉选择标准速率（扩展至 3,000,000），同时也支持用户手动输入任意数值。

### 3.2 串口网络转发 (Serial-over-Network)
*   **功能描述**：将本地串口的数据通过 TCP/UDP 转发到网络，允许远程计算机像访问本地串口一样访问设备。
*   **实现细节**：
    *   **双向透传**：串口接收的数据 -> 网络广播；网络接收的数据 -> 写入串口。
    *   **环路避免**：实现了智能过滤逻辑，防止本地回显数据被错误地当作新数据再次发送到网络，造成死循环。
    *   **多客户端同步**：采用 UDP 广播或 TCP 多连接并发模型，确保多个工程师可以同时查看同一串口的调试信息。

### 3.3 SSH 双重回显修复
*   **问题**：早期版本在 SSH 连接中出现了输入字符重复显示（如输入 `ls` 显示 `llss`）。
*   **原因**：VTE 控件开启了本地回显，而 SSH 远程 Shell 也通过网络返回了回显。
*   **修复**：在 `TerminalTab` 中引入 `local_echo` 属性。
    *   **串口模式**：`local_echo = TRUE` (由终端负责显示输入)。
    *   **SSH 模式**：`local_echo = FALSE` (禁用本地显示，完全依赖服务器返回)。

### 3.4 交互体验优化
*   **键盘驱动**：为所有对话框实现了 `GtkEventControllerKey`。
    *   检测 `GDK_KEY_Return` -> 触发默认操作（连接/确定）。
    *   检测 `GDK_KEY_Escape` -> 触发取消/关闭操作。
*   **独立窗口化**：抛弃了移动端风格的 Sheet 对话框，改为桌面端标准的 `GtkWindow`，支持拖拽、通过任务栏管理，更符合开发者习惯。

### 3.5 低分辨率自适应布局
*   **问题**：在树莓派等 640x480 屏幕（如 PiOS 默认）下，底部状态栏曾被内容区挤到可视区域之外。
*   **方案**：
    *   状态栏移到主布局底部，不再参与内容区高度竞争。
    *   会话侧边栏/内容区允许收缩；会话列表关闭自然高度传播。
    *   欢迎页改为可收缩容器，避免把最小高度顶死。
    *   检测屏幕分辨率，低于 800x600 时启用**紧凑模式**：压缩标题栏、Tab 栏、工具栏与发送栏高度，并隐藏顶部快捷工具栏。
*   **调试**：内置布局高度诊断日志（发布版移除），可在运行时打印各区域实际分配高度，便于定位高度被谁占用。

---

## 4. 编译与打包

### 4.1 构建系统
项目使用 **Meson** 构建系统，配置清晰，依赖明确。
```bash
meson setup build
meson compile -C build
```

### 4.2 依赖项
*   `gtk4`, `libadwaita-1` (UI)
*   `vte-2.91-gtk4` (终端核心)
*   `libserialport` (串口)
*   `libssh` (SSH)
*   `json-glib-1.0` (配置)

### 4.3 AppImage 打包
为了实现“一次构建，到处运行”，采用 AppImage 格式打包。
*   **主要挑战**：Libadwaita 应用在不同发行版上若无对应主题，界面会回退到极简风格，导致深色模式失效或字体看不清。
*   **解决方案 (`packaging/AppRun`)**：
    编写了自定义的 `AppRun` 启动脚本，打包时强制注入环境变量：
    ```bash
    export GTK_THEME=Adwaita
    export XDG_DATA_DIRS="${APPDIR}/usr/share:${XDG_DATA_DIRS}"
    export GSETTINGS_SCHEMA_DIR="${APPDIR}/usr/share/glib-2.0/schemas"
    export MYTERMINAL_LOCALEDIR="${APPDIR}/usr/share/locale"
    ```
    这确保了无论用户的主题如何，AppImage 内部始终使用标准的 Adwaita 主题渲染，保证了一致的视觉体验。

*   **启动噪音抑制**：为避免加载宿主机的 gvfs GIO 模块和 accessibility bus 探测产生的告警，`AppRun` 额外设置：
    ```bash
    export GTK_A11Y=none
    export NO_AT_BRIDGE=1
    export GIO_USE_VFS=local
    unset GIO_EXTRA_MODULES
    export GIO_MODULE_DIR="${APPDIR}/usr/lib/gio/modules"
    ```

*   **AppStream metadata**：应用提供 `com.github.myterminal.metainfo.xml`，随包安装到 `usr/share/metainfo/`，满足 AppStream 规范，便于提交到 AppImageHub 等软件中心。

---

## 5. 项目文件结构索引

```
MyTerminal/
├── src/
│   ├── app/                # 应用程序入口与主窗口
│   ├── connection/         # 串口、网络、SSH 底层实现
│   ├── terminal/           # 终端 Widget 封装 (TerminalTab 等)
│   ├── ui/                 # 通用 UI 组件 (TabManager, Menubar, 状态栏, 侧边栏等)
│   │   ├── dialogs/        # 各类功能对话框 (核心业务逻辑所在)
│   │   └── widgets/        # 自定义控件 (如 serial_plotter)
│   ├── config/             # 配置存取、会话管理
│   ├── sftp/               # SFTP 客户端
│   └── utils/              # HEX、日志、文件传输工具
├── po/                     # gettext 翻译 (zh_CN / zh_TW / ja)
├── data/                   # desktop 文件、图标、AppStream metadata
├── packaging/              # 打包脚本与资源
│   ├── package.sh          # 一键打包脚本
│   └── AppRun              # 自定义启动器
├── meson.build             # 构建定义
└── PROJECT_DOCUMENTATION.md # 本文档
```

## 6. 构建与运行

```bash
# 配置并编译
meson setup build
meson compile -C build

# 运行
./build/src/myterminal

# 打包 AppImage (aarch64)
cd packaging && ./package.sh
```

## 7. 路线图 / 待办
- [ ] 为所有新增功能（SFTP、示波器、多终端执行、分屏、i18n 等）补充界面文案翻译。
- [ ] 完善 SSH 隧道/SFTP 的错误处理与重连策略。
- [ ] 补充单元测试与 CI 构建。
- [ ] 提交 AppImage 到 AppImageHub。
