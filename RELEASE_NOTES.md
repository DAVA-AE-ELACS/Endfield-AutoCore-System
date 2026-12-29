# ELACS BETA 2.8.1 更新说明

- 版本：BETA 2.8.1（C11 核心 + C++17 Win32 原生界面 + Windows 内置 OCR）
- 发布类型：补丁版（`2.8.0 → 2.8.1`，仅尾号 +1，不新增功能位）
- 适用：Windows 10 / 11 x64，《明日方舟：终末地》

## 本次变更
1. **便携化（只写解压后的文件夹）**：
   - 配置：`<exe 同级>\AutoPickup.ini`，移除 `%LOCALAPPDATA%` 回退路径；目录不可写时仅在内存使用默认配置，不向其他目录写入。
   - 运行日志：由 `%LOCALAPPDATA%\AutoPickupBeta280\auto-pickup.log` 改为 `<exe 同级>\logs\auto-pickup.log`（超过 1 MB 轮转为 `.old`）。
   - 自检日志：改为 `<exe 同级>\logs\selftest.log`；自检配置往返临时文件由 `%TEMP%` 改为 `<exe 同级>\logs\` 并在自检结束删除。
   - 程序不再读写 AppData、Temp 或其他外部目录；整个程序文件夹可直接用 WinRAR 打包，解压到任意路径即用。
2. 版本标识、关于页、窗口类名、互斥量、自启值同步升级为 2.8.1 / AutoPickupBeta281；默认配置注释更新为「自动拾取物品配置中勾选」。
3. 保留 2.8.0 全部功能：带图物品配置 127 项（图标 + 勾选框，采集 83 / 收集 44 分类折叠与全选）、可展开「综合探索」（采集 / 打开 / 触碰 / 查看 / 收集）、OCR 由勾选内容驱动、附加关键词默认留空、页面滚轮滚动。

## 验证
- Windows 上 `--selftest`：12 项全部 PASS（含物品数据与内嵌图标：items=127 采集=83 收集=44 mask=1 res=1；Windows OCR 合成帧识别；主界面冒烟）。
- 便携化验证：运行与自检后仅在程序文件夹内生成 `AutoPickup.ini` 与 `logs\`（`auto-pickup.log` / `selftest.log`），确认不创建 `%LOCALAPPDATA%\AutoPickupBeta281`、不向 `%TEMP%` 留文件。
- Windows Defender 自定义扫描：0 威胁。
- 未在前台游戏内做实机按键测试（测试期间游戏在运行，未发测试按键、未抢焦点）。

## 文件清单
- `AutoPickup-BETA2.8.1.exe` — 单文件可执行程序
- `README.md` — 完整说明
- 源码与资源：本仓库根目录（`src/`、`assets/icons/`、`assets_src/`、`build.sh`、`build.cmd`）

## 使用提示
- 双击 exe 后，同目录自动生成 `AutoPickup.ini` 与 `logs\auto-pickup.log`；关于页「打开日志目录」会直接打开该 `logs` 文件夹。
- 在「自动拾取物品配置」展开分类勾选需要的物品，或展开「综合探索」勾选场景动作；命中已勾选文字即快速单点拾取键 10 下（每下 30ms、隔 22ms；长按期间先松开再恢复；600ms 冷却）。
- OCR 依赖系统自带简体中文 OCR 组件（本机已安装）；艺术字、低对比度或极小字可能漏识，可用开发者模式「演练模式」观察日志并调整勾选或附加关键词。
- 若 Defender 误报未签名自动化 exe，请提交微软误报反馈或在本人电脑添加信任，不要关闭整个实时防护。