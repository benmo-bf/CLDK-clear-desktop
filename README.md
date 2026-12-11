# cleardesktop

**个人圈子分享版 / Shared inside a personal circle**

给同学和熟人用的修改版，不是官方 Lume。路人请谨慎下载：安装包未签名，和原作者发布的不是同一份。

This build is shared with classmates and people I know. It is not official Lume. If you found this page by chance, download with care: the installer is unsigned and is not the package published by the original author.

本仓库是修改版，产品名是 **cleardesktop**，不是官方 Lume。原作者是 **Lume 作者**，原仓库是 [HloongDev/Lumedesktop](https://github.com/HloongDev/Lumedesktop)。“Lume”名称、标志和图标不在 AGPL 授权范围内，仍归原作者。这个修改版的窗口标题、托盘、安装包和快捷方式使用 cleardesktop，并换了一枚自己的图标。

## 原作者

- 著作权：Copyright (C) 2026 Lume 作者
- 原仓库：https://github.com/HloongDev/Lumedesktop
- 许可：GNU AGPL-3.0，全文见 [`LICENSE`](LICENSE)。第三方组件仍按各自许可，见 [`THIRD-PARTY.md`](THIRD-PARTY.md)
- 修改起点：上游公开源码。[`SOURCE-REVISION.txt`](SOURCE-REVISION.txt) 记为 1.1.6，提交 `a38f30bf86b495d70ab45ba488acd088090ac44e`，导出时间 2026-12-05

## 下载

个人圈子分享版，路人谨慎下载。 / Personal-circle build. Strangers should download with care.

修改版安装包：[cleardesktop-setup-1.1.6.exe](https://github.com/benmo-bf/lumedesktopplus/raw/installer/cleardesktop-setup-1.1.6.exe)（未签名，2026-12-11，93,173,696 字节，SHA-256 `5A0745F7DBA111B0BA75190956E331D2E7AFDD3F78757E5ADD17158A3005013A`）。安装包显示名、快捷方式和窗口标题是 cleardesktop。源码在 `main`。

原作者的官方签名安装包单独在原仓库：[LumeSetup-1.1.6.exe](https://github.com/HloongDev/Lumedesktop/releases/download/v1.1.6/LumeSetup-1.1.6.exe)（[版本说明](https://github.com/HloongDev/Lumedesktop/releases/tag/v1.1.6)）。92,933,144 字节，SHA-256 `f2e5d85e15f4102e69e3e289204aa49f1039f32f6795127fb251b42135c50558`，2026-12-05 由 HloongDev 发布。

## 本仓库改了什么

修改时间 2026-12-11，仓库 [benmo-bf/lumedesktopplus](https://github.com/benmo-bf/lumedesktopplus)。其余功能仍是原作者的代码。

- **收纳项右键改为 Windows 菜单。** 点在文件、文件夹或快捷方式上打开系统菜单，底部加「移出收纳」，只去掉收纳条目，不删除文件。标题、标签和空白处仍是原来的收纳菜单。选中图标后按菜单键或 Shift+F10 走同一条路径。见 `native-rebuild/platform/windows/organizer/shell_context_menu.cpp`、`native-rebuild/apps/shell/organizer_session.cpp`。
- **Windows 11 先出简略菜单。** 系统版本不低于 22000、且没有按着 Shift 时，菜单是未展开的简略项，并跟随系统应用的明暗色。按住 Shift，或点「显示更多选项」，才打开完整菜单。见 `shell_context_menu.cpp`。
- **收纳可以放此电脑、回收站、控制面板。** 第一次启动放进默认「桌面」集合；删掉后不会自动加回。空白处菜单「添加系统图标」可以再加。这三项按 shell 命名空间快捷方式保存，右键是它们自己的系统菜单。见 `organizer_session.cpp`、`native-rebuild/core/organizer/organizer_model.h`、`native-rebuild/core/organizer/organizer_store.cpp`、`native-rebuild/platform/windows/widget_ui/LumeWidgetMenu.cpp`。
- **快捷方式不显示箭头角标。** 收纳里的快捷方式图标不叠加系统箭头。程序启动时向当前用户的 `Shell Icons\29` 写入一张空白图标（`%LOCALAPPDATA%\Lume\no-shortcut-arrow.ico`），桌面上的箭头也会消失；资源管理器里的快捷方式箭头会一起消失。没有写 HKLM。见 `native-rebuild/apps/shell/main.cpp`。
- **只为了在这台机器上编译和打包。** `native-rebuild/tools/build-folia-runtime.ps1` 避开 Windows PowerShell 5.1 把 npm 警告当成失败。`native-rebuild/packaging/webview2-runtime.json` 改成 2026-12-11 这份微软已签名的 WebView2 引导包哈希。`native-rebuild/music-runtime/package.json` 与 `package-lock.json` 里酷狗依赖的压缩包改经 `gh-proxy.com` 下载，内容哈希未改。

回收站放在收纳的「桌面」里，右键是 Windows 11 简略菜单。「清空回收站」来自系统，「移出收纳」在最下面。

![收纳中的回收站打开 Windows 11 简略菜单](showcase/organizer-windows-menu.png)

---

这是 Lume Windows 桌面客户端（壁纸、桌面组件、任务栏、Dock、灵动岛、音乐等）的源码。
本次导出的版本和源码提交写在 [`SOURCE-REVISION.txt`](SOURCE-REVISION.txt)。
源码同步与官网安装包发布分别进行；同版本号也可能包含后续修复，请用源码提交号区分快照。

**原作者公开版本：1.1.6** · [原作者的 Windows x64 安装包](https://github.com/HloongDev/Lumedesktop/releases/download/v1.1.6/LumeSetup-1.1.6.exe) · [版本说明](https://github.com/HloongDev/Lumedesktop/releases/tag/v1.1.6) · [构建说明](BUILDING.md)

## 功能

- 静态与动态壁纸、桌面组件和个性化材质。
- Dock、启动台和 Windows 任务栏美化。
- 灵动岛、日历、待办、倒数日与桌面时钟。
- 音乐播放、歌词可视化及在线音乐平台适配。

## 目录

| 入口 | 内容 |
|---|---|
| [`native-rebuild/`](native-rebuild/) | 客户端源码、资源、测试与构建脚本 |
| [`BUILDING.md`](BUILDING.md) | 编译、测试和安装包生成方法 |
| [`THIRD-PARTY.md`](THIRD-PARTY.md) | 第三方组件与许可 |
| [`SOURCE-REVISION.txt`](SOURCE-REVISION.txt) | 本次源码快照版本与来源 |

## 软件展示

![Lume 桌面组件、启动台与 Dock 界面](showcase/lume-desktop-software-overview.png)

![Lume Dock 交互演示](showcase/lume-desktop-dock-motion.gif)

![Lume 桌面界面交互演示](showcase/lume-desktop-wide-motion.gif)

## 许可

Copyright (C) 2026 Lume 作者

本程序（包括 Lume 作者自己编写的全部代码）按 **GNU Affero General Public License 第 3 版（AGPL-3.0）**
发布，全文见 [`LICENSE`](LICENSE)。第三方组件保留其原有许可，见下文。

你可以按 AGPL-3.0 的条款使用、研究、修改和再分发本程序。本程序不提供任何担保。
AGPL-3.0 第 7 条允许保留商标条款：本授权不包括使用 “Lume” 名称、标志和图标的权利。
这份修改版使用自己的名称 cleardesktop 和图标 `native-rebuild/packaging/cleardesktop.ico`。

程序中包含的第三方组件按各自的许可使用，清单和对应义务见 [`THIRD-PARTY.md`](THIRD-PARTY.md)，
许可原文随代码放在对应目录里（`licenses/`、`*/licenses/`、`*NOTICE*`、`*SOURCES*`）。主要包括：

- Folia Major（AGPL-3.0）：音乐界面的可视化、歌词特效、背景与材质，以及在线音乐协议。
- Mineradio（GPL-3.0）：星河粒子特效（经 Folia 移植）。
- TranslucentTB 2026.1（GPL-3.0）：Windows 11 任务栏核心，源码与 Lume 补丁见
  `native-rebuild/vendor/taskbar-runtime/2026.1/`。
- 以及 Three.js、PixiJS、React、Tiptap、KaTeX、lunar-javascript、OpenCC、nlohmann/json 等宽松许可的库。

不在本仓库里的部分：

- **服务端**（账号、壁纸目录与下载、更新信息）不随客户端分发，不在本源码范围内。客户端连接这些
  服务的地址写在源码里，你可以改成自己的服务。
- **壁纸播放器 mpv**：安装包里的 `wallpaper-runtime/mpv.exe` 是第三方预编译程序（独立进程运行），
  见 `THIRD-PARTY.md` 的 mpv 一节；Lume 自己写的 mpv 插件 `lume-mpv-stream.dll` 的源码在
  `native-rebuild/platform/windows/wallpaper/lume_mpv_stream.cpp`。

## 免责声明

- 本仓库源代码仅供学习、研究与技术交流使用。
- 在线音乐功能仅在用户以**本人的第三方音乐平台账号**登录后，于该账号已有的权限范围内播放内容、读取歌单与歌词，
  仅供个人学习、欣赏使用，不涉及任何商业用途，Lume 亦不以该功能谋取商业利益。
  本项目与相关平台不存在任何合作、授权或从属关系，相关名称与商标归其各自所有者所有。
- 本项目**不提供、也不接受**任何破解、解锁会员、绕过付费、下载或导出受保护内容的功能或代码贡献。
  歌曲、歌词、封面等内容的著作权归其权利人所有。
- 使用第三方服务须遵守该平台的用户协议。因使用本项目导致的账号限制、封禁或其他后果，由使用者自行承担。
- 请勿将本项目用于任何违反法律法规或侵害他人合法权益的用途。基于本项目的修改版本及其使用，由修改者和使用者自行负责。
- 如权利人认为本项目的内容侵犯了其合法权益，请通过 GitHub Issues 联系，我们会在核实后及时处理。
- 本程序按“现状”提供，不提供任何明示或默示的担保，详见 `LICENSE` 第 15、16 条。

## 构建

见 [`BUILDING.md`](BUILDING.md)。
