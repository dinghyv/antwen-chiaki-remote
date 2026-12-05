[English](README.md) | **简体中文**

# Antwen Remote

基于 [chiaki-ng](https://github.com/chiaki-ng/chiaki-ng) 定制的 PlayStation 远程游玩（Remote Play）客户端。在上游串流能力的基础上，重新做了桌面 / 掌机双模式界面，并加入多 PSN 账号切换、内置 PS 商店与奖杯查看、补帧与画质增强等功能。

支持串流 PlayStation 4 / PlayStation 5 主机，局域网与互联网远程连接均可使用。

## 主要特性

### 本仓库的定制功能

- **双模式界面**：桌面模式与掌机模式一套 UI 自适应，掌机模式下支持 SDL2 手柄全程导航界面，无需触屏或鼠标
- **多 PSN 账号切换**：可保存多个 PSN 账号并一键切换；Windows 下通过 WebView2 内嵌页面完成 PSN 登录，不用再手动抓取账号 ID
- **内置 PS 商店**：在应用内浏览 PS Store，支持查看各地区价格与商店子页面
- **奖杯与好友**：查看自己与好友的资料页和奖杯列表，奖杯支持打包查看与搜索；PSN 数据统一分页同步
- **补帧与画质增强**：
  - C2 运动补偿帧插值器，可将串流帧率补至更高刷新率
  - 一键帧混合（Frame Mixer）与 FSR 锐度调节滑杆
  - `Ctrl+O` 呼出 FPS 性能 HUD，附带基线遥测用于排查卡顿
- **独立品牌与打包**：应用名 Antwen Remote，Windows 可执行文件为 `antwen-remote.exe`，安装包使用独立 AppId，可与上游 chiaki-ng 并存安装

### 继承自 chiaki-ng 的能力

- PS4 / PS5 远程游玩串流，支持互联网远程连接（打洞 / 中继）
- DualSense / DualShock 4 手柄支持：触摸板、陀螺仪、震动与 DualSense 触觉反馈、自适应扳机
- 硬件视频解码（FFmpeg / Vulkan 等）、Opus 音频、麦克风回传与回声消除
- 主机自动发现、局域网唤醒（Wake-on-LAN）、PIN 配对注册

## 与上游的区别

本仓库 fork 自 chiaki-ng **1.10.1**。串流协议层（lib）基本沿用上游实现，定制集中在 GUI 层：界面、PSN 账号与商店 / 奖杯功能、显示增强（补帧、FSR、HUD）以及 Windows / Linux 的打包发布流程。上游的通用文档同样适用于本项目，见 [docs](docs/) 目录。

## 下载与安装

正式构建通过 GitHub Actions 发布在本仓库的 [Releases](https://github.com/dinghyv/antwen-chiaki-remote/releases) 页面：

- **Windows**：安装版与便携版（解压即用），多架构
- **Linux**：AppImage，多架构

> 请只从本仓库的 Releases 页面下载。其他网站提供的同名下载与本项目无关。

## 快速开始

1. 确保主机与运行本应用的设备在同一局域网（首次配对需要），并在主机上开启远程游玩：`设置 → 系统 → 远程游玩`
2. 打开应用，在设置中登录 PSN 账号（Windows 下会弹出 WebView2 登录页；可添加多个账号随时切换）
3. 应用会自动发现局域网内的主机；选择主机后输入屏幕上显示的配对 PIN 完成注册
4. 点击主机即可开始串流。串流中可按 `Ctrl+O` 查看帧率与性能信息

互联网远程游玩的配置方式与上游一致，详见 [docs/setup](docs/setup/) 中的说明。

## 从源码构建

依赖（主要项）：CMake ≥ 3.10、C++ 编译器、Qt 6、SDL2、FFmpeg、OpenSSL、Opus、protobuf、json-c、libevent、miniupnpc、speexdsp、Vulkan。Windows 下可通过 vcpkg（见仓库根目录 `vcpkg.json`）或 MSYS2 提供依赖。

```bash
git clone --recursive https://github.com/dinghyv/antwen-chiaki-remote.git
cd antwen-chiaki-remote
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

各平台的详细构建与打包说明见 [CONTRIBUTOR_GUIDE.md](CONTRIBUTOR_GUIDE.md) 与 [docs](docs/) 目录；Windows / Linux 的自动化构建流程在 [.github/workflows](.github/workflows) 中。

## 项目结构

| 目录 | 说明 |
| --- | --- |
| `lib/` | 串流协议与核心库（沿用上游） |
| `gui/` | Qt 图形界面（含本仓库的双模式 UI 与 PSN 功能） |
| `cli/` | 命令行客户端 |
| `android/`、`switch/`、`steamdeck_native/` | 其他平台的工程与原生组件（沿用上游） |
| `docs/` | 使用与配置文档 |

## 致谢

- [chiaki-ng](https://github.com/chiaki-ng/chiaki-ng) —— 本项目的上游，感谢 streetpea 及所有贡献者
- [Chiaki](https://git.sr.ht/~thestr4ng3r/chiaki) —— 原始项目，由 Florian Märkl 开发

## 许可证

本项目以 GNU 通用公共许可证第 3 版（GPLv3）发布，详见仓库根目录的 [COPYING](COPYING) 文件；第三方组件的许可证见 [LICENSES](LICENSES) 目录。

## 免责声明

本项目与 Sony Interactive Entertainment 没有任何隶属或授权关系，未经其认可或认证。PlayStation、PS4、PS5、DualSense、DualShock 为 Sony Interactive Entertainment 的商标。
