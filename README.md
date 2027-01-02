# VoCarplay

![VoCarplay 图标](tile.png)

> 此开发分支基于 `SensusCarPlay-CN v1.0.34-beta-cn`（`9330930`），修复导航音频交接与音频流切换，统一优化仪表布局及面积缩放，移植 CN 1.0.35 的 EGLImage 和上游 1.0.21 的日夜联动、平滑切屏，并修复连接恢复、原车资源恢复及蓝牙重试问题。第二轮审查进一步修复麦克风跨会话隔离、驱动清理、主屏与仪表恢复、命令确认、导航声道恢复及安全的接收器交接。详情见 [修复记录与上游版本对照](docs/nav-audio-amap-investigation.md)，仍需实车确认。

> **独立应用标识**：VoCarplay，PackageID `0x000000EB`，PartNumber `99000234AA`。可与原 CN CarPlay+（`0x000000EA`）及上游 SensusCarPlay（`0x000000E9`）共存安装。日志导出目录为 `VoCarplay`。这些应用共用车机的仪表、音频及 CarPlay 资源，切换前请停止另一应用的连接与随车启动，并退出其界面。

沃尔沃 Sensus 车机（IHU 3.2，Windows CE 7）上的自研 CarPlay 接收器：中控整屏 CarPlay，同时把手机地图和导航指示投到仪表盘。

它不是放大或复制原车 CarPlay，而是一个与车机自带 CarPlay 并行运行的第二个接收器：自己与 iPhone 配对，并向手机请求两块屏幕。

* **中控画面：** 748 × 856 像素（原来 748 × 480），支持触摸。支持的车机图形驱动可使用 EGLImage 导入解码帧，经像素校验后直接由 GPU 读取，失败时自动回到 CPU 上传路径。半屏磁贴显示实时 CarPlay 时画面铺满 748 × 504（顶部标题条 72 行由应用绘制，上方 107 行触摸仍归车机），画面内可直接触摸操作。开启「实时磁贴」后，半屏与全屏之间的切换保留旧画面并平滑过渡至手机的新布局，确认新布局与画面后恢复触摸，超时自动请求关键帧并尝试恢复连接。未投屏时磁贴显示状态卡片，点整张卡片打开全屏。
* **日夜模式：** 「CarPlay 主题」默认为自动，跟随车机的日夜信号，主题变化稳定约三秒后更新中控 CarPlay 外观和仪表地图；也可手动指定浅色或深色。iPhone 的 CarPlay 外观需设为自动。
* **仪表地图：** 独立的 640 × 480 仪表地图，无闪烁；中控显示别的应用时仪表仍保留。仪表统一使用优化后的显示协议和窄安全区，默认请求 960 × 720 完整仪表场景、顶部导航提示与 ETA。私有仪表图层采用 VoCao V62 的面积加权缩放原理，高分辨率画面等比缩回 640 × 480，亮度与色度均使用面积滤波。设置页的「仪表显示」可调显示内容（地图 + 导航 / 仅地图 / 仅导航）、导航提示位置、分辨率（640 × 480 / 720 × 540 / 800 × 600 / 960 × 720）、地图显示范围（-5 ~ +5）、到达时间与地图下方音乐信息。960 × 720 的默认物理尺寸为 165 × 124 mm，最远档（-5）扩大至 210 × 158 mm；新的安全区映射到仪表中央 x=172–468、y=36–412。布局、分辨率和显示范围的物理尺寸在重新连接后生效，音乐信息可立即选择关闭、切歌时或始终显示。升级保留已有设置，支持比例尺命令的导航 App 还可即时缩放。
* **车况卡片：** 主界面读取原车数据（`QtVictoriaIF.dll` 与 `AppSettingLib.dll`）：续航里程、平均油耗、瞬时油耗，以及车门/尾门/车窗/天窗和胎压是否与记录的“正常状态”不一致。工程模式可记录一次车辆正常状态。原车不提供当前车速；平均车速字段在部分车机上跳动，只记录到日志，不显示。
* **声音：** 音乐、导航播报、电话与 Siri 走车机扬声器和麦克风；设置页「CarPlay 声音输出」可选原车导航音频 / 媒体音频 / 语音助手音频（默认媒体音频）。原车导航音频：音乐走媒体输出（媒体音量旋钮），导航播报走车机 Notice（kind `0x13`）+ `RG Output2`（44.1 / 48 kHz，导航音量旋钮），播报时应用在本地按「导航播报时压低媒体音量」档位对音乐淡出/恢复，不暂停，也不向车机发送 `duckAudio` 的分贝/时间；媒体音频模式下，音乐及导航播报直接混合到 `Compress Audio Output`，共用媒体音量。音乐暂停时，只要 CarPlay 仍为当前音源，导航也可以单独打开媒体输出。语音助手音频模式在播放媒体时保留导航音源 21 + `RG Output`（16 kHz 单声道）路径。独立导航通道不可用时自动把播报混入当前音乐输出。
* **方向盘媒体键：** FDB 与 Qt 两条输入路径使用独立队列，接收器对同一次按键的跨路径事件配对去重，再按至少 40 ms 的按下、释放间隔发送至手机。不同按键及连续操作均独立处理。
* **不留痕迹：** 不修改车机文件和设置；内存中的改动在结束时复原，重启后消失。
* **运行报告：** 可保存到 U 盘，包含本地 IPv4 连接诊断信息，默认不记录姓名和密钥。

本开发分支是 [LuSuAllen/SensusCarPlay-CN](https://github.com/LuSuAllen/SensusCarPlay-CN) 的独立 fork，原项目源自 [klusekP/SensusCarPlay-Source](https://github.com/klusekP/SensusCarPlay-Source)。当前版本基于 CN `1.0.34-beta-cn`，保留中文简洁主界面、磁贴状态卡片、车况卡片、AOA 探测、CarLife 探测及历史冷启动封装工具。各版本完整改动记录与上游合并说明见 [docs/changelog.md](docs/changelog.md)，工作原理见 [docs/how-it-works.md](docs/how-it-works.md)。

> [!CAUTION]
> **安装非官方软件可能永久损坏车机。** 本软件按原样提供，不附带任何担保，使用风险自负，作者不对任何损坏负责。
>
> 原工程主要在 2022 款沃尔沃 S60（IHU 3.2、12.3 英寸仪表盘）上验证。VoCarplay 1.1.0-beta 根据早期测试版的实车反馈修订了仪表及音频行为，具体实车表现待复测。请先在停车状态测试。

> [!IMPORTANT]
> **与沃尔沃、Apple、Google 无关。** 仓库中不包含任何车机固件、CarPlay 实现、密钥或证书。iPhone 由车机内置的认证芯片应答，所以只能在车里工作。让原车 CarPlay 安静的部分只对它所适配的 `DiPO.exe` 生效，其余情况保持原样并在报告中说明。

## 文档导航

| 文档 | 内容 |
|---|---|
| [docs/how-it-works.md](docs/how-it-works.md) | 工作原理与协议细节 |
| [docs/status.md](docs/status.md) | 实车验证状态逐项说明 |
| [docs/changelog.md](docs/changelog.md) | 改动记录与版本历史（1.0.34-beta-cn → 0.14.5） |
| [docs/known-issues.md](docs/known-issues.md) | 已知问题与后续计划 |
| [docs/nav-audio-amap-investigation.md](docs/nav-audio-amap-investigation.md) | 1.0.34 导航杂音、高德仪表问题与上游 / VoCao 对照 |
| [docs/versioning.md](docs/versioning.md) | 版本号与发布字母完整台账 |
| [docs/building.md](docs/building.md) | 商店仓库产物、U 盘 VBF 打包、冷启动封装与发布同步 |
| [docs/gitee-release-sync.md](docs/gitee-release-sync.md) | Gitee Release 自动同步配置 |
| [docs/ai-contributor-prompt.md](docs/ai-contributor-prompt.md) | 给 AI 编程 Agent 的贡献提示词 |

## 目前情况

| 功能 | 状态 |
|---|---|
| 有线 CarPlay、中控画面与触摸、仪表地图与导航指示、音乐与 Siri | 可用 |
| 电话、收音机互切、方向盘按键、车机“CarPlay”磁贴打开本应用、随车启动 | 上游版本起可用；本分支未逐项实车复测 |
| CarPlay 车机图标、仪表显示设置（显示内容 / 提示位置 / 分辨率 / 缩放 / 到达时间）、车况卡片、AOA/CarLife 有线探测 | 实验性或**待实车验证** |
| 无线 CarPlay（iPhone） | 实验性，目前不成功 |
| 无线 CarPlay（安卓 HyperCar / CarWith） | 可用 |
| 无 Homebrew 冷启动封装 | 1.0.16 起不再提供新的（外壳字母 `ZZ` 已用尽） |
| 其它车型 / IHU 版本 | 未验证 |

逐项验证情况、限制与细节见 [docs/status.md](docs/status.md)；已知问题与后续见 [docs/known-issues.md](docs/known-issues.md)。

## 安装与更新

### 先装 Homebrew（车上还没有的话）

VoCarplay 推荐通过 Homebrew 应用商店安装和更新。如果车机应用列表里还没有 **Homebrew**，先装它：

1. 准备一个 **FAT32** 格式的 U 盘，把 [Homebrew 官方 Release](https://github.com/aaayd/SPAppstore/releases) 中对应的安装文件复制到 U 盘**根目录**（不要放进文件夹），并移除 U 盘上其它 `.vbf` 文件。
2. 把 U 盘插到车上，车机会提示 **Gracenote** 软件更新——那就是 Homebrew，确认安装。
3. 安装完成后**保持 U 盘插着**，下车锁车，等 4–5 分钟让车机彻底断电。
4. 重新上车解锁，确认应用列表里出现 **Homebrew** 后，就可以拔出 U 盘。

> Homebrew 由 [aaayd/SPAppstore](https://github.com/aaayd/SPAppstore) 发布。已有 Homebrew 的车机也可以直接在 Homebrew 内更新。

### 方式一：Homebrew 应用商店

VoCarplay 实车测试版采用 U 盘部署包，安装步骤见下文。商店索引 [spappstore.json](spappstore.json) 目前保留项目元信息。

### 方式二：U 盘手动安装（本次测试版推荐）

从 [VoCarplay Releases](https://github.com/wzuhyl/SensusCarPlay-Source/releases) 或开发分支的 [Build 工作流产物](https://github.com/wzuhyl/SensusCarPlay-Source/actions/workflows/build.yml) 获取对应版本的 `VoCarplay_v*.vbf`。安装 ZIP 内包含 VBF、SHA256 校验值及操作说明。在停车状态下停止旧版的连接，等待资源归还后退出应用。将 VBF 放到 FAT32 U 盘的一个子文件夹，打开 **Homebrew → Repositories → Install from USB**，选择该文件并核对应用名 VoCarplay 与安装版本。Homebrew 会读取 VBF 的应用清单并处理安装记录。

如需回退，在 Homebrew 的 **Apps → Manage → Versions** 中选择保留的上一版本，或重新安装已验证的旧 VBF。Homebrew 的版本备份不包含配对与设置数据，请按需另行备份。

### 已安装的其他 CarPlay

VoCarplay 使用 `\HDD3\Qt\0x000000EB\data\` 存放设置和配对密钥，首次安装需要重新设置及连接 iPhone。原有 CN 和上游的数据目录独立。

切换接收器前，关闭原应用的随车启动，停止连接并退出应用界面，再连接 VoCarplay。若原接收器仍运行，新的接收器将提示无法同时启动。U 盘根目录的 `VoCarplay-off.txt` 可以单独关闭 VoCarplay 的随车启动。

无 Homebrew 的历史冷启动封装属于原 CN 版本，当前 fork 未发布新的冷启动封装。

### 版本号

* 当前源码构建版本为 `86` / `1.1.0-beta`，`31667039` 部署型 VBF 外壳字母为 `DY`。已公开发布的首个测试版为 `79` / `1.0.34-vocarplay-beta1`。完整版本字母台账见 [docs/versioning.md](docs/versioning.md)。
* 冷启动封装外壳版本字母：1.0.16 起不再提供新的冷启动封装（最后为 1.0.15 的 `ZZ`，外壳字母已用尽）；台账同样见 [docs/versioning.md](docs/versioning.md)。
* 本 fork 固定使用 `0x000000EB`，其应用身份和数据目录独立于 CN 的 `0x000000EA` 与上游的 `0x000000E9`。

## 使用

1. 插上数据线，打开 VoCarplay（或启动后自动连接）。首次连接按提示在 iPhone 上解锁并允许 CarPlay。
2. 应用启动后会自动开始有线连接；如果没连上，点 **连接 CarPlay**，然后解锁 iPhone 并插线。
3. 回到桌面时磁贴显示状态卡片；实时投屏时磁贴只保留小图标标题条和状态提示，点标题栏或卡片可回到全屏。车机 Home 键只会最小化到磁贴，不会自动抢回全屏；投屏中点击 iPhone 上的车辆/App 图标会打开应用主页，点「返回 CarPlay」回到投屏。
4. 拔掉数据线约 2 秒内会判定断开并显示「已断开 / 等待重连」，重新插好并解锁 iPhone 会自动恢复；也可以点 **重新连接**。接收器停止时会先发布恢复状态，等待原车资源完成归还后允许重新连接。
5. 点击底部 **保存日志到 U 盘** 会把运行报告（`odbiornik.txt`、`view.log` 等）写到 U 盘；**清除数据** 会删除应用保存的全部数据，包括已配对手机的密钥。
6. 停止：点 **断开连接 / 停止**，iPhone 重新插拔一次，车机自带 CarPlay 即恢复；如果不行，重启车机。

主界面：**连接 CarPlay / 断开连接 / 重新连接**，上方有车况卡片（续航 / 平均油耗 / 瞬时油耗 + 门·窗与胎压状态），底部 **保存日志到 U 盘** 与版本号。测试无线期间主按钮会变为 **改用有线**（先停测试，结束后自动转有线连接）。

**设置** 页（「通用 / 仪表显示 / 测试」三标签页）：通用页有应用外观（浅色 / 深色 / 自适应随车灯）、CarPlay 主题（自动随车灯 / 浅色 / 深色）、**CarPlay 声音输出**（原车导航音频 / 媒体音频 / 语音助手音频，默认媒体音频）、**导航播报时压低媒体音量**（不压低 / 轻微 / 标准 / 深度，默认标准）与当前仪表设置摘要；仪表显示页可调显示内容（地图 + 导航 / 仅地图 / 仅导航）、导航提示位置、分辨率（默认 960 × 720）、地图显示范围（11 点刻度和 − / + 按钮）、到达剩余时间与地图下方音乐信息。布局、分辨率和显示比例在重新连接后生效，音乐选项立即生效，「恢复默认」位于底部说明旁；测试页保留标签栏，可随时切回通用/仪表显示，并保留工程模式的 CarLife AOA、无线测试、日志/存储、随车启动等全部功能。原车导航音频把音乐留在媒体声道（媒体音量旋钮）并把导航播报走车机 Notice + `RG Output2`（导航音量旋钮），独立调节导航与媒体音量；媒体音频模式将导航播报直接混入媒体音频，使用媒体音量旋钮；语音助手音频模式在播放媒体时保留 1.0.33 的导航音源 21 + `RG Output` 路径。四种「导航播报时压低媒体音量」档位由应用在本地对音乐做淡出/恢复，只影响播报时音乐压低多少，各音频通道都适用。

工程模式（主界面右下角版本号连点 5 次进入，右上角“退出工程模式”返回）：九行连接状态；**随车启动** 开关（开/关后接收器下次随车机启动/不再随车启动）；**复制屏幕程序到 U 盘**（无 U 盘时禁用）；**记录车况正常状态**（车辆通电、门窗全关且胎压正常时点一次）；**AOA 探测**（插上安卓手机后点一次，约 90 秒，不需要 U 盘；结果写到车机内的 `aoaprobe.txt`，探测结束若检测到 U 盘会自动导出，否则插上 U 盘后点底部「保存日志到 U 盘」导出；上一份保留为 `aoaprobe_prev.txt`）；U 盘状态行；**连接 / 重新连接 / 停止**、**保存日志到 U 盘**（无 U 盘时禁用并显示“未检测到 U 盘”，失败时显示“保存失败·重试”）、**清除数据**、**无线测试 / 停止测试**。

停止连接会等待原车仪表、音频和网络资源完成归还。如果出现“正在恢复原车资源”，请等待恢复完成。持续未恢复时请停车重启车机。普通保存日志只导出应用报告。需要屏幕程序用于适配分析时，可在工程模式主动选择复制操作。

### iPhone 连不上时

如果应用一直停在“等待 iPhone”，或者车机报 CarPlay 连接错误，可能是原车 CarPlay 先把 iPhone 抢走了。以下步骤帮助过一位 V60（2020 款，IHU 3.2）车主：

1. 在车机设置里关闭“Apple CarPlay 自动启动”。
2. 插上 iPhone，手动打开一次车机自带的 CarPlay。
3. 拔掉 iPhone。
4. 打开 VoCarplay，点击 **连接 CarPlay**。
5. 此时再插上 iPhone。

这只是绕行办法，不一定每台车都有效。如果无效，请带上车型与年份、IHU 版本、iOS 版本，以及 **工程模式 → 保存日志到 U 盘** 的日志报告到 [本 fork](https://github.com/wzuhyl/SensusCarPlay-Source) 反馈。

## 构建与测试

需要 Python 3.9 或更新版本；运行测试需要 macOS 与 clang，以及 FFmpeg 和 OpenSSL。

```sh
git clone --branch feature/cn-1.0.34-nav-audio-cluster https://github.com/wzuhyl/SensusCarPlay-Source.git
cd SensusCarPlay-Source
pip install -r requirements.txt
python build.py
bash tests/run.sh
```

产物在 `out/package`。`python preview.py` 可在电脑上预览界面；`python preview.py --test` 自测按钮与布局（含中文界面、工程模式、车况卡片、AOA 探测按钮与随车启动开关）。

打包商店仓库产物、U 盘 VBF、无 Homebrew 冷启动封装 VBF，以及 GitHub Release 同步到 Gitee 等发布细节见 [docs/building.md](docs/building.md)。

## 目录

| 目录 | 内容 |
|---|---|
| `src/receiver.cpp` | 接收器：会话、地图、仪表、防火墙（不带 Qt） |
| `src/main.cpp`, `qml/` | 应用界面：窗口、中控画面、触摸、声音与麦克风 |
| `src/bluetooth.cpp`, `bluetooth.h` | 无线 CarPlay 路径，独立进程 |
| `src/boot.h` | 随车启动：切换 `ManifestFile.ini` 里的 `ServiceProcessName1` 行 |
| `src/car.h` | 车况：读取 `QtVictoriaIF.dll` 的车辆数据与 `AppSettingLib.dll` 的平均/瞬时油耗，维护“正常状态”基准 |
| `src/home.h`, `src/icon.h`, `icon.py` | 1.0.12 上游：CarPlay 车机图标（120×120 PNG）与点击回桌面（Home 键） |
| `src/aoaprobe.h` | AOA 探测（1.0.13 起，1.0.15 优化日志保存）：验证车机自带 `aoap.dll` 能否把安卓手机切换为 USB 配件模式，只读记录手机数据 |
| `src/full.h` | 全屏请求与磁贴回到全屏的状态机 |
| `src/wheel.h`, `tiles.h`, `route.h`, `present.h`, `reopen.h`, `libraries.h` | 上游 0.16 ～ 1.0.11 加入的按键、磁贴、音源、窗口、仪表选择与 DiPO 文件等功能 |
| `src/hotspot.h`, `places.h` | 车机热点与我们的地址 |
| `src/call.h`, `dns.h` | 在热点中寻找手机并请求连接 |
| `src/shared.h` | 两个进程共享的内存 |
| `tests/` | 模拟手机与车机 |
| `host/`, `ihu/`, `tools/` | 车机编译所需 |
| `tools/coldstart/` | 无 Homebrew 冷启动封装 VBF 的构建与校验 |

## 参与改进（欢迎车友/朋友一起动手）

这个项目不少改动都借助了 AI。如果你或身边懂一点编程的朋友愿意帮忙修 Bug、补功能、验证新车型、整理文档，不需要车在身边，也不一定要自己写代码：把提示词整篇复制给 Codex / ChatGPT / Claude Code 等 AI 编程 Agent，它会按仓库规范在**同一个仓库里从最新 `main` 开一个 `feature/` 新分支**（分支名带你的名字或要修的 bug/功能，例如 `feature/alice-fix-xxx`），复现问题、改代码、跑本地验证，然后帮你提交 Pull Request（PR）。

**完整提示词：** [docs/ai-contributor-prompt.md](docs/ai-contributor-prompt.md)（打开后整篇复制，最后一节填上要修的问题或要做的功能）

也可以直接对 AI 说：

```text
请读取本仓库的 docs/ai-contributor-prompt.md，按其中的要求完成下面的任务：<在这里写要修的问题或要加的功能>
```

**流程：**

1. AI 按提示词在仓库里复现、修改并本地验证，给出验证证据；
2. **不需要 Fork，直接在同一个仓库工作**：新功能或重点修复从最新的 `main` 开一个以 `feature/` 开头的新分支（例如 `feature/alice-fix-xxx`、`feature/nav-ui`），把改动推送到这个分支；不要直接推 `main`（如果还没有推送权限，可以先在 Issue 里说一声，由 LuSuAllen 把你加为仓库协作者）；
3. 在 GitHub 上从你的 `feature/` 分支向 `LuSuAllen/SensusCarPlay-CN` 的 `main` 提交 PR，写清问题、改法、测试输出和是否上过真车；
4. **测试通过并审核后才合入 `main`**：由 LuSuAllen 审核并在测试通过后把修改并入 `main`。合并只看代码、验证证据和风险，不看关系；有价值的修改都会保留贡献者署名和感谢，合并后你的分支可以删除。

**分支与版本后缀约定（外部贡献者和 AI Agent 同样遵守）：**

* 新功能或重点修复统一在新开的 `feature/` 分支开发、推送并提 PR；`main` 始终保持可用的稳定版本，不直接向 `main` 提交功能分支的改动；
* `feature/` 分支上打出的测试包，版本名必须带 `alpha` 或 `beta` 后缀（CN 包沿用 `-alpha-cn` / `-beta-cn`，例如 `1.0.31-beta-cn`），不能伪装成稳定版；
* 合并后的 `main` 稳定包去掉 alpha 后缀：正式包只用版本号（例如 `1.0.31`）；若仍在 beta 验收期，可保留 `-beta-cn`，但不要再带 `alpha`；
* 版本号、`app.conf`、`spappstore.json`、安装包和发布资产由维护者在合并/发布时统一修改，普通贡献者不要自行修改（除非任务明确要求）。

**审核时重点看：**

* 改 QML 必须通过 `python tests/qml51.py`（车机是 Qt 5.1.1），不能破坏现有构建和测试；
* 保留本分支既有特性（中文界面、磁贴与车况卡片等），不要在对齐上游时覆盖掉；
* 不修改 `app.conf` 版本号、`spappstore.json`、安装包等发布资产（除非任务本身就是发布）；
* 不提交车机私有文件、固件、VBF、日志、DLL 或任何账号密钥；
* 涉及真车刷写的改动要写清验证情况和风险，未经车主同意不得操作真实车辆。

遇到问题请在 GitHub Issue 里贴日志和复现步骤（先自行检查并删除个人隐私/车辆信息）。不熟悉 Git 的朋友也可以直接把 diff 或改好的文件交给维护者整理 PR。

## 许可

[GNU General Public License v3.0 or later](LICENSE)，按相同许可和附带源码的方式使用、修改和分发，不附带担保。

部分组件有各自许可，均兼容，见 [NOTICE.txt](NOTICE.txt)。

| 部分 | 来源 | 许可 |
|---|---|---|
| 协议 | [LIVI](https://github.com/f-io/LIVI), Lasse Heitgres | GPL-3.0-or-later |
| 声音、麦克风、仪表、防火墙布局、蓝牙、`ihu/` 构建工具 | [SensusAndroidAutoPlus](https://github.com/aaayd/SensusAndroidAutoPlus), aaayd | GPL-3.0 |
| `ihu/openihu/` | [OpenIHU](https://github.com/x119/OpenIHU), X119 | MIT ([LICENSE-sdk.txt](LICENSE-sdk.txt)) |
| `host/`, `src/main.cpp`, `tools/` | sensus-apps, AYastrebov | MIT ([LICENSE-host.txt](LICENSE-host.txt)) |
| `third_party/bearssl/` | [BearSSL](https://bearssl.org), Thomas Pornin | MIT |

## 致谢

**基于 Lasse Heitgres 的 LIVI（https://github.com/f-io/LIVI）。** 没有它就没有接收器。

感谢 **aaayd** 的仪表与声音以及 Homebrew（[SPAppstore](https://github.com/aaayd/SPAppstore)，PolyForm Noncommercial 1.0.0）、**X119** 的 OpenIHU、**AYastrebov** 的应用宿主、**sls13n** 对 Qt 接口的研究，以及 **nis057489**（[Sensus-CarPlay-Core](https://github.com/nis057489/Sensus-CarPlay-Core)）提供的 `DiPO.exe` 校验值。本项目独立开发，不隶属于上述任何项目，也未获其背书。

## 请作者喝杯咖啡

这个项目按 GPL-3.0 完全开源，源码和安装包都可以免费使用，Issues 反馈和交流也永远免费，赞助完全自愿。

如果你用我的分支省事了，或者想支持我继续投入时间和 AI 算力去调 iPhone 无线 CarPlay、优化安卓无线体验，可以扫码请我喝杯咖啡。金额随意，不附带任何优先级承诺，每一份支持都是继续折腾的动力。

| 微信赞赏码 | 支付宝（个人） | 支付宝（经营，支持信用卡 / 花呗） |
|---|---|---|
| <img src="sponsor.jpg" alt="微信赞赏码" width="230" /> | <img src="sponsor-alipay.jpg" alt="支付宝个人收款码" width="230" /> | <img src="sponsor-alipay-business.jpg" alt="支付宝经营收款码" width="230" /> |

微信、支付宝任选其一即可；没有微信支付习惯的话用支付宝扫码也行。
