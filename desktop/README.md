# DS5Dongle Battery · 离线配置与 RTSS 电量

适用于 Windows 10/11 x64、DS5Dongle v0.8.0、DualSense 和 DualSense Edge。

## 使用

1. 运行 RTSS，启用 **Show On-Screen Display**，然后运行 `DS5DongleBattery.exe`。电量监测可直接离线使用。
2. 双击托盘图标打开 **0.8 原版配置网页的离线副本**。请完整解压 ZIP，并将 `web-0.8` 文件夹与 EXE 放在一起。程序直接读取并校验随包提供的网页，首次打开也可以断网。再次双击会将已有配置窗口带到前台，最小化的窗口会恢复。窗口使用已安装的 Chrome，找不到 Chrome 时使用 Edge。托盘程序只监听本机 `127.0.0.1:38508`。
3. 首次使用时点网页的 **连接** 并选择手柄。本机地址拥有独立的 WebHID 授权。常规配置、按键映射、快捷键、读取、保存到 Flash 和重连 USB 均由原版网页处理。
4. 在 **常规配置 → 操作 → RTSS** 输入显示文本并点 **保存显示文本**。设置保存在当前 Windows 用户下，约两秒内反映在 RTSS 中。留空并保存可恢复原样。
5. 在同一面板勾选 **登录 Windows 时自动启动托盘程序**，下次登录当前账户时程序会在托盘中运行。默认关闭，取消勾选立即移除启动项。若移动了程序或换用新版，请在新位置重新勾选。若曾在 Windows 的「启动应用」中禁用此项，请在那里重新启用。
6. 关掉配置窗口即可继续游戏。托盘每两秒采样一次，手柄断开时清除电量行，连接恢复后自动显示。右键托盘选择 **退出** 可停止监测。托盘菜单、悬停提示、手柄电量状态和 RTSS 连接提示会跟随配置页的语言，重启后沿用上次选择。首次选择前使用 Windows 显示语言，未支持的语言回退到英语。

| 写法 | 电量 90%、充电时的显示 |
| --- | --- |
| 留空 | `DualSense 90% (charging)` |
| `D{电量}C` | `D90%C` |
| `D{数值}C` | `D90C` |
| `DS5 {电量} [{状态}]` | `DS5 90% [charging]` |

模板占位符可使用网页当前语言书写。切换语言会更新输入框中的已知占位符、提示和预览。四种写法在 RTSS 中都显示相同的英文状态，如 `90% [charging]`。自己输入的普通文字会原样保留。

| 网页语言 | 电量与状态模板 | 仅数字 |
| --- | --- | --- |
| 中文 | `{电量} [{状态}]` | `{数值}` |
| English | `{power} [{status}]` | `{value}` |
| Русский | `{заряд} [{статус}]` | `{значение}` |
| Français | `{batterie} [{état}]` | `{valeur}` |


支持重复占位符和单行文本，最多 120 个 UTF-16 单元。电量按固件的 10% 档位显示，充满显示 100%，未知电量用 `?` 表示。字符显示取决于 Windows ANSI 代码页与 RTSS 字体。模板保存在 `HKCU\Software\DS5DongleBattery\DisplayTemplate`，与适配器的 Flash 设置独立。

## 从源码构建

使用 Visual Studio 2022 的 C++ 桌面开发工具、Windows SDK 和 CMake 3.20 或更新版本。从仓库根目录运行

```powershell
cmake -S desktop -B desktop/build -G "Visual Studio 17 2022" -A x64
cmake --build desktop/build --config Release
ctest --test-dir desktop/build -C Release --output-on-failure
```

构建过程可离线完成。构建完成后，`Release` 目录包含程序、使用说明、许可和完整的 `web-0.8` 目录。网页文件缺失或校验失败时，请重新解压发布包。`battery_checks.exe --probe` 可读取一次真实固件版本和电量。

## 来源与许可

| 组件 | 来源与许可 |
| --- | --- |
| 固件、设备协议 | 基于 [awalol/DS5Dongle v0.8.0](https://github.com/awalol/DS5Dongle/tree/77d378effcda11abee87f9be1ac31d6518e87560)。保留 © 2026 awalol 和随附的 MIT LICENSE。 |
| 桌面代码、RTSS 文本设置 | 本项目新增代码采用 MIT。RTSS 共享内存布局参考已安装 SDK 的 RTSSSharedMemory.h。[公开槽位示例](https://github.com/spencerhakim/RTSSSharedMemoryNET/blob/master/RTSSSharedMemoryNET/OSD.cpp) |
| 0.8 原版网页与美术资源 | 此版本随包保留[上游 0.8 发布版](https://ds5-0.8.awalol.eu.org/)的原始文件。文件清单和固定哈希见 web_assets.cmake。[网页 0.8 源码](https://github.com/awalol/ds5dongle-config-web/tree/0.8)及打包依赖保留各自权利和声明。 |
| cpp-httplib | [yhirose/cpp-httplib v0.69.0](https://github.com/yhirose/cpp-httplib/tree/v0.69.0)，MIT。本机 HTTP 服务使用原始头文件。随附 LICENSE-cpp-httplib.txt。 |
| 托盘图标 | 使用 DS5 Bridge Config.ico，来自原版网页应用。图标权利归原权利人。 |
| RTSS 与固件子模块 | RTSS 由用户单独安装，适用原供应商许可。固件引用的 [WDL](https://github.com/justinfrankel/WDL) 和 [Opus](https://github.com/xiph/opus) 遵循各自许可。 |
