# CN 1.0.34 导航音频与高德仪表排查

## 范围与结论

实车反馈为原车导航音频偶发整段播报带电流声，高德仪表的缩放、车辆位置 / 朝向箭头、转向箭头和预计到达时间异常。

对照的固定源码：

* [CN v1.0.34-beta-cn，9330930](https://github.com/LuSuAllen/SensusCarPlay-CN/tree/933093090cfebfecd05d7c19ed3f2eb8e2129963)。
* [上游 v1.0.20-beta，2f72a7c](https://github.com/klusekP/SensusCarPlay-Source/tree/2f72a7c5f2902023194d0f6f136c3abae65eb3d1)。
* [VoCao WH/V75，3ae7ff3](https://github.com/317241647/VoCao-Carplay/tree/3ae7ff3)。

本分支从 CN 1.0.34 的提交修复音频并发缺陷，并新增高德兼容布局、960 × 720 解码缩放和连接中的相对缩放控制。高德仪表显示效果与杂音是否消失需要实际车辆验证。

## 1. 音频：媒体和导航线程共用混音临时缓冲

CN 的 `Notice::play()` 在原车导航声道模式下调用 `fill(..., DirectionsOnly)`，与此同时媒体线程的 `playLent()` 也调用 `fill()`。原实现的 `static int mix[Frames*2]` 由两者共用：一方清零、另一方累加 / 转换的操作会重叠，即使最终 WaveOut 样本缓冲不同，中间采样仍会互相污染。

上游 1.0.20 的 `fill()` 使用静态混音临时缓冲。CN 新增的独立 Notice 播报线程让 `fill()` 有了并发调用场景。

修复将 `fill()` 的临时混音数组改为调用私有的栈数组（约 3.75 KiB），并将每次输出的帧数作为参数传递。媒体与导航各自使用适合的缓冲长度，音源和音量策略沿用 CN 1.0.34。

新增 `voice parallel-mix` 回归测试：两个线程同步开始，以不同帧数反复生成各自的测试采样，检查输出内容和写入长度，并验证两个输出不会互相污染。

* 最初复现测试在原共享缓冲实现中产生了 3,085,608 个错误采样，断言失败。错误数量依赖调度。
* 修复后测试，包括不同帧数的扩展用例，检测到 0 个错误采样。
* 混音缓冲污染已通过回归测试验证，车辆上的播报杂音待复测。

## 2. 高德：VoCao 有可参考的实车方案

VoCao 文档报告了高德原生仪表导航、转向卡和 ETA 的实车验证；其代码与文档应一起看。以下是协议事实和几何参数对照，没有把 VoCao 的进程注入代码复制到本工程。

| 项目 | CN 1.0.34 / 上游 1.0.20 | VoCao WH/V75 |
|---|---|---|
| 接收架构 | 自建 CarPlay 接收器，音频也由 App 播放 | 沿用车机 DiPO / DipoClient 会话，增加图像处理和仪表流 |
| 地图 URL | 可选标准场景、`/map`、`/instructioncard`；默认有 `showCompass=no`、`showETA=yes`、`showSpeedLimit=user` | 固定标准场景：`maps:/car/instrumentcluster?showETA=yes&maneuverLayout=topAligned&showSpeedLimit=no` |
| 申请的仪表画布 | 640×480 / 720×540 / 800×600，毫米尺寸同步放大 | 960×720，165×124 mm，缩回 640×480 输出 |
| 安全区（换算到 640×480） | x=88, y=42, w=464, h=370 | x=168, y=36, w=304, h≈373；原画布值 252,54,456,560 |
| 首帧后重新请求 | `cluster::due()` 按非默认设置决定是否补一次 `showUI`；`askMap()` 发 `showUI` 与 `forceKeyFrame` | 首个地图图像帧后发 `showUI` + `updateViewArea`，再至多补两次，间隔 1.2 秒 |
| 缩放方式 | 分辨率设置改变布局尺度；另有 ±5 档 `changeMapZoomLevel` 比例尺命令 | 高分辨率画布整体等比缩小；不是 CN 的 ±5 档命令实现 |

参考位置：VoCao [`core/map.c`](https://github.com/317241647/VoCao-Carplay/blob/3ae7ff3/core/map.c)、[`core/inside.c`](https://github.com/317241647/VoCao-Carplay/blob/3ae7ff3/core/inside.c)、[`docs/cluster-map-and-cards.md`](https://github.com/317241647/VoCao-Carplay/blob/3ae7ff3/docs/cluster-map-and-cards.md)。

### 本分支的仪表改动

1. 默认仪表使用完整仪表场景、顶部提示、ETA 开启，以及 800 × 600 画布和等比窄安全区。所有显示内容、分辨率和比例尺使用同一仪表协议。旧五字节配置中的自动位置和 640 × 480 默认值迁移为顶部和 800 × 600，带格式标记的设置及原兼容预设的分辨率继续生效；分辨率在重新连接后生效。
2. 仪表显示描述加入 `Instrument Cluster` 属性和额外屏幕能力，声明 30 fps。解码输出的最大宽度和仪表缩放工作区均扩展为 960 像素，最终仪表平面维持 640 × 480。
3. 首帧后以 1.2 秒间隔发送仪表 UUID 的 `showUI` 与 `updateViewArea`，最多三次。仪表地图内容由手机渲染。
4. 地图缩放按已成功发送的档位计算差值，向手机发送步进命令。恢复标准档会反向发送之前的步进量；发送失败会有限重试。单独修改缩放不再重发场景，设置读取失败也不会清除当前配置或重置缩放。
5. 分辨率调整影响手机绘制布局的尺度，地图比例尺命令则由导航 App 处理。高德是否响应比例尺命令、是否绘制车辆和转向箭头及 ETA，需用实际手机确认。

960 × 720 的输入像素数为原始 640 × 480 的 2.25 倍。800 × 600 相比 960 × 720 减少 30.6% 的输入像素，按 30 fps、无填充的 NV12 计算，每秒解码图像数据量约为 21.6 MB（960 × 720 为 31.1 MB）。仪表的最终输出均为 640 × 480。调低默认分辨率为车机解码及 CPU 缩放预留余量，960 × 720 仍可在设置中选择。实际帧率及高德布局效果需实车对比。

### 适配范围

* VoCao 的原厂会话架构与 CN 的独立接收器不同。此分支根据公开的显示几何、协议参数和实车记录独立实现兼容布局，继续使用 CN 的解码和仪表输出路径。
* 窄安全区来自 VoCao 的实际车辆标定。不同车机仍需确认仪表可见范围。

## 3. 建议的实车 A/B 顺序

恢复默认仪表设置，重新连接手机并启动实际高德导航，检查车辆位置、转向卡片、预计到达时间和路线显示。使用相同仪表设置对照 Apple 地图。

随后分别测试 960 × 720 和默认 800 × 600 分辨率（每次重连），以及连接中的 ±5 档比例尺变化和恢复标准档。听取原车导航声道连续播报时是否仍有杂音，确认媒体音量恢复正常。

需要的证据：高德版本、车型 / IHU 版本、当前仪表选项；`view.log` 的 `[nav]` / `[voice]` / `[lent]` / `[sound]` 行和接收器报告的 `[map]` / `[events]` 行，尤其是场景 URL 与缩放命令是否发出。仅在本地使用并先去除身份和位置信息，不把原始车机日志提交进仓库。

根据结果分流：如果分辨率调整有效而比例尺调整无效，优先判断导航 App 是否处理缩放命令。如果原生卡仍缺失，结合仪表可见范围、手机 App 和接收器日志继续定位场景选择或绘制问题。

## 4. 本地验证记录

* macOS ARM 主机复跑 `tests/run.sh`，40 项中 39 项通过。唯一失败是 `tests/bluetooth.cpp` 第 87 行的蓝牙时序断言，单独提取 CN 1.0.34 原始源码重新编译后复现相同失败。
* clang ASan / UBSan 并发音频、仪表配置、960 × 720 像素输出、EGLImage 解码缓冲、模拟手机的默认仪表和实时缩放测试，以及新增的发送超时回归测试全部通过。
* Qt 5.1 接口检查、Qt 6.10 预览、普通与 packed NV12 shader 离屏像素检查均通过。使用仓库指定的 Zig 0.17.1 构建成功，生成 WinCE ARM 应用包。

版本号为 1.0.34-beta-cn，作为开发分支等待实车测试和后续发布。

## 5. CN 1.0.35 与上游 1.0.21 跟进记录（2027-01-01）

CN [v1.0.35-beta-cn](https://github.com/LuSuAllen/SensusCarPlay-CN/releases/tag/v1.0.35-beta-cn) 的提交为 `e15de8e`，与 1.0.34 的共同祖先是 1.0.32 显示优化提交 `90def8c`。两条开发链各有独立修复。因此从 1.0.34 的现有音频与断线修复链中选择适用的源码变更。

| 1.0.35 来源 | 本分支处置 |
|---|---|
| [`b12630c`](https://github.com/LuSuAllen/SensusCarPlay-CN/commit/b12630c) EGLImage 中控直通显示 | 已移植。保留 NV12 像素校验和 CPU 回退，修复该提交中 EGLImage 路径恢复未保存的 Qt 纹理绑定问题。960×720 仪表继续使用现有像素输出。待实车确认帧率。 |
| [`8af4ac9`](https://github.com/LuSuAllen/SensusCarPlay-CN/commit/8af4ac9) 发送超时和会话来源 | 已移植。设置两秒发送期限，事件加密发送失败结束会话，仪表和中控数据流限制为会话手机，共用已有 H.264 尺寸解析器。保留 CN 1.0.34 的有线 2.2 秒 / 无线 5 秒判定。 |
| [`d1c285c`](https://github.com/LuSuAllen/SensusCarPlay-CN/commit/d1c285c) 异常过滤及仪表保护 | 已移植。崩溃处理过滤普通异常，恢复音源列表，仪表连续两次中断启动后才停用。 |
| [`7fa941e`](https://github.com/LuSuAllen/SensusCarPlay-CN/commit/7fa941e) 接收器清理与独立日志线程 | 已移植解码器退出后停止维持旧地图及接收器启动时清理遗留音频状态。孤儿接收器恢复和异步日志导出可以后续独立跟进。 |
| `c2562c9`、`023bccf` 音频对齐、失败恢复和借用声音归还 | CN 1.0.34 的 `c87c736` 已包含对应音频改动。本分支的混音缓冲修复继续适用。 |
| [`e15de8e`](https://github.com/LuSuAllen/SensusCarPlay-CN/commit/e15de8e) 方向盘确认键接听 / 挂断 | 值得后续移植并实车验证通话状态与媒体键切换。 |
| `74eb00e`、`db372ae`、`d7afe50` | 后续可分别跟进自启动的重复验证、原车关闭自动 CarPlay 时的启动请求，以及停止自动导出车机程序和导航内存的行为。 |
| `80f3a6f` 清理未参与编译的第三方文件 | 优先级低，迁移时应核对 CN 自有的 CarLife 探测依赖。 |

上游 [v1.0.21-beta](https://github.com/klusekP/SensusCarPlay-Source/releases/tag/v1.0.21-beta) 对应 `f1b470d`（2027-01-01 09:59 UTC）。相对 1.0.20，本分支的适配进度如下。

* 日夜模式（[#54](https://github.com/klusekP/SensusCarPlay-Source/pull/54)）已移植。复用 CN 车况的实时日夜信号，模式变化稳定三秒后向手机发送 `setNightMode` / `uiAppearanceUpdate`。通用设置提供自动、浅色和深色选择，仪表主题随连接描述和带仪表 UUID 的实时命令发送，参考 [VoCao 的仪表协议](https://github.com/317241647/VoCao-Carplay/blob/3ae7ff3/docs/cluster-map-and-cards.md)。高德对连接中仪表主题命令的实际响应待验证。
* 半屏 / 全屏平滑切换（[#42](https://github.com/klusekP/SensusCarPlay-Source/pull/42)）已移植到 CN 的 748 × 504 和 748 × 856 布局。在手机新布局到达前等比显示旧画面并淡入新画面，覆盖车机取消切换、VideoConfig 先到及解码尺寸变化。平时使用 EGLImage，必要时将切换期间的图像暂存为普通纹理。实车开启「实时磁贴（实验性）」后测试。
* 从 CarPlay 图标直接进入设置（[#53](https://github.com/klusekP/SensusCarPlay-Source/pull/53)），后台维持投屏。可以改善调节音频和仪表时的操作，CN 已有从图标返回主页的入口。
* IHU 3.1 已获得 Homebrew 安装支持，发布依据包括三辆车的反馈。主要面向 IHU 3.1 车辆。
* 1.0.20 的仪表歌曲名称、专辑及封面使用特定 DiPO / DIMManager 版本的原厂显示接口，适宜在道路信息和 ETA 布局实车稳定后独立验证。方向盘长按语音键调用 Siri 的相关路径已经存在于 CN。

本轮本地主机验证共 42 项，41 项通过。日夜信号防抖及模式保存、模拟手机的双向主题切换和仪表命令、布局标记、旧帧缓存和解码尺寸切换、快速反向切换、无 CSeq 的回复匹配、车机未到达目标区域的回退以及 800 / 960 分辨率测试均通过。Qt 着色器淡入测试和 WinCE ARM 构建成功。唯一失败为上一轮已复现的 `tests/bluetooth.cpp:87` 蓝牙时序断言。

尚未合并的上游工作也值得关注。

* [#55 独立导航音量](https://github.com/klusekP/SensusCarPlay-Source/pull/55) 是最相关的草案。IHU 3.2 实车验证了普通 Notice + RG Output2 + 本地淡出与恢复；其测试覆盖无 `unduckAudio`、输出拒绝、阻塞和重连。CN 1.0.34 已采用相近的路径并保留四档媒体压低量，可继续关注草案中的失败恢复行为。
* [#43 有线重连](https://github.com/klusekP/SensusCarPlay-Source/pull/43) 提出六次有界重试、退避与会话状态同步，有独立策略测试，待上游整合和实车验证。
* [#61 DiPO 兼容](https://github.com/klusekP/SensusCarPlay-Source/pull/61) 扩展校验值 `0x0F5D5C05`，与歌曲显示相关的模拟用例已通过，完整实车报告待确认。应根据具体车机校验值决定适配。
* [#56 仅仪表模式](https://github.com/klusekP/SensusCarPlay-Source/pull/56) 在接收中控流的同时延迟解码和显示，方便保留原车中控界面。主机测试通过，待真实车辆验证。
