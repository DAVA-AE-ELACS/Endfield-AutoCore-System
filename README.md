# ELACS · 终末地集成工业辅助系统

**Endfield AutoCore System** — 面向《明日方舟：终末地》的轻量 Windows 桌面辅助工具

> 作者：**大卫在塔卫二养鳄鱼** · 单文件 exe

ELACS 是一个托盘常驻、全局快捷键开关的轻量桌面小工具：在游戏前台时循环长按拾取键，并通过 Windows 自带中文 OCR 识别画面交互文字，按需勾选物品或探索动作后自动完成交互；不读内存、不注入游戏、不切换窗口。

## 兼容性

Windows 10 / 11 的 64 位版本均可使用；正在开发 32 位版本和 ARM 版，以及 Mac 跟移动版。

## 功能特性

- **自动拾取**：在终末地大世界循环长按拾取键（默认 `F`，每轮 1800ms、间隔 250ms），期间可正常走位。
- **自动拾取物品配置**：收录森空岛终末地 WIKI 物品 127 项，每项带图标与勾选框，按分类折叠（采集 83 项 / 收集 44 项），支持一键全选。
- **综合探索**：可展开卡片，提供采集 / 打开 / 触碰 / 查看 / 收集 5 个带图场景动作，独立勾选。
- **OCR 文字匹配**：调用 Windows 内置中文 OCR（`Windows.Media.Ocr`，`zh-Hans-CN`），只扫描画面中部交互提示区域；命中已勾选物品名、综合探索动作、附加关键词或模块自动追加词后，快速单点拾取键 10 下（每下 30ms、间隔 22ms；长按期间先松开再恢复；600ms 冷却）。2.8.2 起自动过滤仓储 / 背包 / 排序列表等菜单文字，避免把库存物品名误当成采集提示。
- **自动跳过剧情**：检测底部 HUD 隐藏后按 `Esc`，冷却 2.2s。
- **仅游戏前台响应**：发键与截屏前都检查终末地窗口是否在前台；切出游戏立即松开按键并暂停，切回稳定后恢复；不切换窗口、不抢占焦点。
- **全局快捷键**：默认 `F9`，冲突时自动回退 `F10 / F8 / F7`。
- **便携化**：配置、运行日志、自检日志全部只写在 exe 所在文件夹内，不写 AppData / Temp；整个文件夹可直接用 WinRAR 打包，解压到任意路径即用。
- **Windows 11 26H2 风格界面**：Fluent 圆角窗口（DWM 圆角 / Mica / 标题栏跟随主题）、侧栏导航、卡片、Per-Monitor V2 DPI 自适应，支持托盘常驻与单实例。
- **深色模式（BETA）**：设置页开关，Win11 26H2 深色 Fluent 全套配色，主窗口、日志窗口、输入框、按钮、标题栏即时同步。
- **多语言（BETA）**：设置页语言下拉提供 简体中文 / 繁體中文（BETA）/ English（BETA），切换后立即生效。
- **默认配置**：127 项自动拾取物品默认全部勾选；自动跳过剧情默认不勾选；开发者选项常驻设置页底部。
- **响应速度修复（3.0.0）**：按下拾取键立即首次 OCR；命中后重置长按计时并立即恢复识别；轮次间隔期间仍每 80ms 持续 OCR，修复捡取后长时间闲置再靠近箱子响应延迟的问题。

## 下载与运行

最新测试版：**BETA 3.0.0**

1. 从 [Releases](https://github.com/DAVA-AE-ELACS/Endfield-AutoCore-System/releases) 下载 [`ELACS-BETA-3.0.0.zip`](https://github.com/DAVA-AE-ELACS/Endfield-AutoCore-System/releases/download/v3.0.0/ELACS-BETA-3.0.0.zip)（或 [`AutoPickup-BETA3.0.0.exe`](https://github.com/DAVA-AE-ELACS/Endfield-AutoCore-System/releases/download/v3.0.0/AutoPickup-BETA3.0.0.exe)），解压到任意文件夹；
2. 双击 `AutoPickup-BETA3.0.0.exe`，首次运行会在同目录生成 `AutoPickup.ini` 与 `logs\`；
3. 打开《明日方舟：终末地》；
4. 在「自动拾取物品配置」中展开分类勾选需要的物品，或在下方「综合探索」中勾选场景动作；若提示只写「采集」/「打开」等通用词，请同时勾选顶部「自动采集（OCR）」/「自动开启探索宝箱（OCR）」；
5. 按 `F9` 或点击主界面按钮开始 / 停止。

> 运行期间产生的所有文件都只留在解压后的程序文件夹内：配置为同目录 `AutoPickup.ini`，日志为同目录 `logs\auto-pickup.log`。

详细更新说明见 [RELEASE_NOTES.md](RELEASE_NOTES.md)。

## 物品配置与识别说明

- 物品名称、分类与图标来自森空岛《明日方舟：终末地》WIKI 物品图鉴，图标已裁剪为 96×96 PNG 并内嵌进 exe，无需额外图片目录。
- 分类映射：WIKI「自然资源（65）+ 珍贵材料（18）」归入**采集**（83 项）；WIKI「采集材料（44）」归入**收集**（44 项）。「打开 / 触碰 / 查看」在物品配置中为空分类，对应场景交互由下方「综合探索」提供。
- OCR 关键词由以下内容自动合并去重：附加关键词 + 已勾选物品名称 + 已勾选综合探索动作 + `自动采集` 追加「采集」+ `自动开启宝箱` 追加「打开」。全部为空时 OCR 不工作。
- OCR 只扫描画面中部交互提示区域（x 22%–88%、y 40%–86%，上限 1600×900 HALFTONE），避开顶部任务栏与小地图。

## 版本号规则

版本号采用语义化三段式：`大版本.功能版本.补丁版本`

- **头一位**：仅大版本更新时递增；
- **中间位**：仅在新增功能时递增（非功能更新不动）；
- **尾部一位**：用于补丁 / 修复 / 其他改动。

例如：2.7.2 → 2.8.0 为新增功能（物品配置 + 综合探索）；2.8.0 → 2.8.1 为便携化补丁；2.8.1 → 2.8.2 为 OCR 误匹配与日志修复补丁；2.8.2 → 3.0.0 为大版本更新（Win11 26H2 界面、深色模式、多语言、默认项与延迟响应修复）。

## 从源码构建

需要 `gcc`、`g++`、`windres`（llvm-mingw / MSYS2 mingw64 / w64devkit 均可），并额外链接 Windows 自带 `-lruntimeobject`（构建脚本已配置）。

Windows 下在工程目录执行：

```bat
build.cmd
```

Linux 交叉构建（llvm-mingw）：

```bash
export CC=/path/to/x86_64-w64-mingw32-gcc
export CXX=/path/to/x86_64-w64-mingw32-g++
export WINDRES=/path/to/x86_64-w64-mingw32-windres
bash build.sh
```

> 构建时 `windres` 会在 `src/` 目录执行并 include `items_res.rc`（图标路径 `../assets/icons/*.png`）。

### 自检

```bat
AutoPickup-BETA3.0.0.exe --selftest
```

自检共 12 项，覆盖默认配置、配置往返、物品数据与内嵌图标、热键映射、提示音 WAV、日志尾部读取、控制器生命周期、游戏窗口检测、前台判断、轻量视觉识别、Windows OCR 合成帧与主界面构建冒烟。

## 目录结构

```text
src/          C11 核心 + C++17 中间层 / Win32 界面 / WinRT OCR 封装 / 物品数据
assets/       127 个物品图标 + 8 个通用动作图标（96×96 PNG）
assets_src/   物品抓取数据与图标生成脚本
build.cmd     Windows MinGW-w64 构建脚本
build.sh      Linux llvm-mingw 交叉构建脚本
```

## 数据来源

- 物品名称、分类与图标：森空岛《明日方舟：终末地》WIKI 物品图鉴（https://wiki.skland.com/endfield/catalog?mainTypeId=1&subTypeId=6&header=0 ）
- OCR：Windows 10 / 11 系统自带简体中文 OCR 组件

## 免责声明

本项目为个人开源项目，与鹰角网络无关，非官方工具。仅供学习与技术交流使用，请在遵守游戏用户协议的前提下使用，使用风险自负；请勿用于商业用途或破坏游戏公平性的行为。
