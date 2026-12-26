# Daydesk

Windows、Linux 和 macOS 的本地个人工作台。Rust 核心不依赖第三方 crate，三个桌面前端分别使用 Win32、GTK 3 和 SwiftUI。

输入待办后按回车添加。macOS 和 Linux 点击复选框切换状态，Windows 双击列表项或使用「完成 / 恢复」。删除无法撤销。随手记每次修改都会写入整个文件，适合短笔记。

## 数据和迁移

| 系统 | 明文文件位置 |
| --- | --- |
| macOS | `~/Library/Application Support/Daydesk/board.txt` |
| Windows | `%LOCALAPPDATA%\Daydesk\board.txt` |
| Linux | `$XDG_DATA_HOME/Daydesk/board.txt`，默认 `~/.local/share/Daydesk/board.txt` |

沿用 Daydesk/1 格式。请关闭两端应用，备份目标端文件后直接复制原文件，保留 UTF-8 和 LF 换行。没有自动合并或云同步。避免多个实例同时编辑同一个文件。

## 本机构建

在项目根目录执行。各平台都需要 Rust stable 和对应的本机工具链。脚本先运行 Rust 测试再编译 Release 版本。

### macOS

使用 macOS 14+ 和 Xcode 16 或更新版本。本机签名，未公证。

```sh
sh build.sh
open build/Daydesk.app
```

### Windows

Windows 10/11 x64，安装 Visual Studio 2022 的 C++ 桌面开发工具、Windows SDK 和 Rust MSVC 工具链。在 x64 Native Tools Command Prompt 中运行：

```bat
build-windows.cmd
build\Daydesk.exe
```

### Linux

使用 GTK 3 桌面运行库及中文字体。在 Debian 12 或 Ubuntu 24.04 上构建：

```sh
sudo apt-get install build-essential pkg-config libgtk-3-dev
sh build-linux.sh
./build/Daydesk
```

本次交叉编译的 Linux x86_64 包动态链接 GTK 3 和 glibc（需 2.34 或以上）。解压后运行 `./Daydesk-linux-x86_64`。

## 开发

`src/lib.rs` 处理数据和文件写入。`Desk.h` 定义 C 接口，调用者在 UI 主线程串行调用并立即复制返回值。`Daydesk.swift`、`native/windows.c` 和 `native/linux.c` 负责界面。增加操作时应同步检查 Swift Action 和 DeskAction 的编号。

`.github/workflows/desktop.yml` 用于以本目录为仓库根目录的 GitHub Actions 三平台构建。可用 `cargo test --offline` 单独检查核心。
