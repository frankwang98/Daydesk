# Daydesk 使用与开发指南

[返回简介](../README.zh-CN.md) · [English guide](guide.md)

**把今天做好。** 一个面向日常工作、无账号、无云服务的本地个人工作台。
Windows、Linux、macOS 使用原生界面，共用零第三方 crate 的 Rust 核心。

## v0.2 · 每日工作闭环

- **早上**：在「今天」直接输入任务，回车添加。给最重要的任务打星（最多三项），其余安排到「本周」或「以后」。这些分类由你调整，不强制设置截止时间。
- **白天**：勾选完成；可编辑任务、移动分类、删除及撤销最近一次删除。未完成的今日任务不需要重新录入，隔天继续保留。
- **下班**：在按日期保存的工作记录里记录进展、问题、解决方法和下一步。点击「复制工作总结」得到 Markdown（所选日期完成的任务、今日待继续事项及当日记录），直接用于日报或自行修改。
- **复盘**：「已完成」显示历史完成日期；工作记录支持前后日期切换及回到今天。旧版本的已完成任务日期未知，以「旧记录」保留，不冒充当日完成。
- **数据**：任务与记录均保存在本机；手动备份 / 恢复，一次删除可跨重启撤销。无需联网，三平台通用数据格式。

工作记录适合短文本，不是富文本编辑器。没有自动同步、AI 处理、邮箱或服务器；不要把公司涉密数据复制到外部服务。

## Daydesk Web · v0.3

[打开浏览器版](https://frankwang98.github.io/Daydesk/)（GitHub Pages，若配置了个人域名会自动跳转）。

浏览器版使用同一 Rust 任务与日志核心，编译为 WebAssembly。桌面与手机自适应的极简单栏界面，支持今日/本周/以后/已完成、设重点、撤销删除、按日期记录和复制/下载 Markdown 总结。支持 PWA 添加至手机主屏幕，在首次完整加载后可以离线打开。不需要账户、后端或云同步。

数据通过 IndexedDB 保存于当前浏览器，自动保留修改前的上一版本；多个标签页不会静默覆盖彼此的数据。可导出或导入 Daydesk/2 文本备份，与桌面数据格式兼容；导入会替换当前数据。浏览器与桌面数据不会自动同步，清理站点数据可能清除记录，请定期导出。Pages 是公开托管站点，同源站点不是隐私隔离边界，不应在此记录公司涉密内容。

开发与验证：

```sh
rustup target add wasm32-unknown-unknown
sh build-web.sh
node tests/web-core.mjs
python3 -m http.server 8000 --directory build/web
```

访问 http://localhost:8000/。浏览器/PWA 回归可使用 Playwright 运行 `python tests/web-browser.py`（事先安装 Playwright 与其 Chromium，或通过 DAYDESK_CHROMIUM 指定已有 Chrome）。Pages workflow 自动构建并部署 main。桌面版本保持 v0.2.0，Web v0.3 为独立界面版本。

## 本地数据与备份

| 系统 | 明文文件位置 |
| --- | --- |
| macOS | `~/Library/Application Support/Daydesk/board.txt` |
| Windows | `%LOCALAPPDATA%\Daydesk\board.txt` |
| Linux | `$XDG_DATA_HOME/Daydesk/board.txt`，默认 `~/.local/share/Daydesk/board.txt` |

- v0.2 自动读取 Daydesk/1，迁移为 Daydesk/2。旧待办与完成状态保留，原随手记转成首次打开当天的记录，旧文件原样备份为 `board.txt.v1.bak`；新格式不可由 v0.1 直接读取。
- 每次实际修改前会保存前一版本为 `board.txt.previous.bak`，再写入临时文件并同步后替换主文件。保存失败不会提交内存状态。使用 OS 文件锁防止同一数据目录同时被多个实例写入。
- 「备份」创建 `board.txt.manual.bak`；「恢复」明确确认后使用这份手动备份，并保留恢复前的主文件为 previous.bak。手动备份会覆盖之前的手动备份。
- **如果主文件无法读取**，应用不会把它清空重写。关闭程序，另存所有文件后，可以把验证可读的 previous.bak 或 manual.bak 复制到 board.txt 再打开。
- 手动跨设备迁移：请先关闭两端应用并备份目标数据，再复制 board.txt（UTF-8、LF）。没有自动合并或云同步。不要在程序运行时通过文件同步工具修改数据。数据为明文，请妥善保管。

## Ubuntu 安装

从 [Releases](https://github.com/frankwang98/Daydesk/releases/latest) 直接下载 `daydesk_0.2.0_amd64.deb`（无需解压）。适用于 Ubuntu 24.04 x86_64；其他发行版需检查运行库兼容性。

```sh
sudo apt install ./daydesk_0.2.0_amd64.deb
```

安装后从应用菜单搜索 Daydesk，或在终端运行 `daydesk`。更新时直接安装新版本；卸载 `sudo apt remove daydesk` 不会删除用户目录中的任务和记录。仍提供 `.tar.gz` 便携构建包。Windows 用户从同一 Release 下载 ZIP 解压运行。

## 本机构建

Rust stable（需支持标准库文件锁，即 Rust 1.89 或更新版本）及对应平台工具链。
脚本运行 Rust 测试并编译 Release 版本，不依赖在线 crate 下载。

### macOS

macOS 14+、Xcode 16 或更新版本。本机签名，未公证。

```sh
sh build.sh
open build/Daydesk.app
```

### Windows

Windows 10/11 x64，Visual Studio 2022 C++ 桌面工具、Windows SDK 和 Rust MSVC 工具链。在 x64 Native Tools Command Prompt：

```bat
build-windows.cmd
build\Daydesk.exe
```

### Linux

在 Debian 12 / Ubuntu 24.04 安装 GTK 3 桌面运行库、开发包及中文字体后构建：

```sh
sudo apt-get install build-essential pkg-config libgtk-3-dev
sh build-linux.sh
./build/Daydesk

# 可选：生成适用于当前构建环境的 DEB 安装包
sudo apt-get install dpkg-dev
sh package-linux.sh
```

## 开发

- `src/lib.rs`：业务模型、重点任务约束、日期、任务筛选、工作总结、版本迁移、原子写入、恢复与文件锁。三平台共享一份实现。
- `Desk.h`：稳定 C ABI，UI 主线程串行调用并立即复制 UTF-8 返回值。
- `Daydesk.swift`、`native/windows.c`、`native/linux.c`：原生界面、剪贴板、系统日期与交互。
- `.github/workflows/desktop.yml`：Linux、Windows 自动构建及核心回归；Linux 生成 DEB 并安装后进行启动检查。macOS 保留原生源码与本机构建脚本，暂不在自动 CI 中运行。
- `main` 的 Windows 和 Linux CI 全部通过后，自动根据 `Cargo.toml` 的稳定版本发布新的 GitHub Release，包含 DEB、Linux 便携包、Windows ZIP 和 SHA256SUMS。已发布的版本不会被覆盖；下一次发布请同步更新 Cargo 版本及锁文件。PR 不发布任何版本。

```sh
cargo test --locked --offline
```

核心回归覆盖 v0.1 数据迁移、重点上限、编辑/分类/撤销、隔天续办、历史日志、Markdown 总结、多实例保护、备份恢复、文件损坏和保存故障。
