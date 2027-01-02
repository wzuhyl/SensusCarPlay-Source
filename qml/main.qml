import QtQuick 2.0

Item {
    id: root
    width: 768; height: 1024
    property int placeX: 0
    property int placeY: 0
    property int placeWidth: 0
    property int placeHeight: 0
    property int banner: 0
    property int lift: banner>72 ? banner-72 : 0   // 车机标题区比 72 高时，窗格上移以填满磁贴
    property int full: 0
    property int resizeEnabled: 0              // 工程模式：实时 CarPlay 磁贴（实验性，上游 1.0.18）
    property int tileVideo: 0                  // 磁贴里正在显示手机画面（不是状态卡片）
    property int touchWide: 748                // 触摸坐标映射宽度：画面 1:1，恒为 748
    property string deviceName: ""             // 已连接设备的名称（接收端从手机的 AirPlay SETUP 读来）
    property string musicTitle: ""             // 正在播放的歌曲（接收端暂无来源，先留空）
    property int videoWidth: 0
    property int videoHeight: 0
    property int videoY: 0
    property int activePane: 0
    property int nativeHost: 0
    property int running: 0
    property int ms: 0
    property int step: 0
    property int problem: 0
    property int wall: 0
    property int shownToPhone: 0
    property int phone: 0
    property int asked: 0
    property int joined: 0
    property int paired: 0
    property int verified: 0
    property int chip: 0
    property int session: 0
    property int offers: 0
    property int live: 0
    property int mainPictures: 0
    property int mainWidth: 0
    property int mainHeight: 0
    property int mapPictures: 0
    property int mapWidth: 0
    property int mapHeight: 0
    property int exported: 0
    property int now: 0
    property int playing: 0
    property int mainError: 0
    property int mapDecoder: 0
    property int mapDrawn: 0
    property int mapDisplay: 0
    property int soundKind: 0
    property int sounded: 0
    property int saving: 0
    property int wiped: 0
    property int sure: 0
    // 车况（原车 QtVictoriaIF）：是否有数据、是否记录过正常状态、门窗与胎压相对正常状态的掩码
    property int carHas: 0
    property int carKnown: 0
    property int carAny: 0
    property int carRecorded: 0
    property int carUnitFuel: 0
    property int carUnitSpeed: 0
    property int carUnitDist: 0
    property int carAvgFuel: 0
    property int carFuelTenths: 0
    property int carNowTenths: 0
    property int carAvgSpeed: 0
    property int carFuelNow: 0
    property int carReach: 0
    property int carOpen: 0
    property int carTyres: 0
    // 随车启动（上游 1.0.0）：开关状态与保存失败提示
property int autoStart: 0
    // 设置页（连接前与从 CarPlay 的 VoCarplay 图标回到主界面后都可以进入）
    property int mapView: 0                              // 仪表显示：0 地图 + 导航，1 仅地图，2 仅导航
    property int mapSide: 3                              // 导航提示位置：0 自动，1 左，2 右，3 顶
    property int mapEta: 1                               // 仪表地图显示到达剩余时间
    property int mapSize: 3                              // 仪表分辨率：640 / 720 / 800 / 960
    property int mapZoom: 5                              // 仪表地图缩放：0 最远，5 标准，10 最近
    property int mapSong: 2                              // 仪表音乐信息：0 关闭，1 切歌时，2 始终显示
    property int settingsTab: 0                          // 设置页：0 通用，1 仪表显示，2 测试
    property int audioRoute: 1                           // CarPlay 声音：0 原车导航，1 媒体音频，2 语音助手音频
    property int audioDuck: 2                            // 导航播报时压低媒体音量：0 不压低，1 轻微，2 标准，3 深度
    property int fpsBadge: 0                             // 工程模式：角落显示实时帧率角标
    property int appHome: 0                              // 从 CarPlay 的 VoCarplay 图标回到应用主界面
    property bool showSettings: false                    // 设置页是否打开
    property bool trackSettings: false                   // 车机上把设置页开/关同步给宿主（preview 默认不发送）
    property bool videoVisible: !!playing && (!!full || !!tileVideo) && !root.appHome && !root.showSettings
    // 外观：0 浅色，1 深色（默认），2 自适应（跟车灯：开灯深色、关灯浅色，与 CarPlay 一致）
    property int theme: 1
    property int carPlayTheme: 0
    property int carNight: 0
    property bool darkMode: theme===1 || (theme===2 && carNight===1)
    property color cBg: darkMode ? "#000000" : "#F2F2F7"
    property color cBgTop: darkMode ? "#121214" : "#FFFFFF"
    property color cBgMid: darkMode ? "#08080A" : "#F7F7FA"
    property color cCard: darkMode ? "#1C1C1E" : "#FFFFFF"
    property color cRowSel: darkMode ? "#2C2C2E" : "#F2F2F7"
    property color cBorder: darkMode ? "#2C2C2E" : "#D1D1D6"
    property color cSegTrack: darkMode ? "#1C1C1E" : "#E9E9EE"
    property color cSegSel: darkMode ? "#3A3A3C" : "#FFFFFF"
    property color cSwitchOff: darkMode ? "#3A3A3C" : "#E5E5EA"
    property color cPanel: darkMode ? "#2C2C2E" : "#E5E5EA"
    property color cText: darkMode ? "#FFFFFF" : "#000000"
    property color cSub: darkMode ? "#8E8E93" : "#6C6C70"
    property color cTert: darkMode ? "#A1A1A6" : "#7C7C82"
    property color cBody: darkMode ? "#E5E5EA" : "#1C1C1E"
    property color cAccent: "#0A84FF"
    property color cFill: "#0B72D9"           // selected fill / primary button (white text 4.7:1)
    property color cOnFill: "#FFFFFF"
    property color cGreen: "#34C759"
    property color cAmber: darkMode ? "#FF9F0A" : "#C77700"
    property color cRed: darkMode ? "#FF453A" : "#FF3B30"
    property color cDivider: darkMode ? "#38383A" : "#E5E5EA"
    property color cLogBg: darkMode ? "#0b1c28" : "#FFFFFF"
    property color cLogText: darkMode ? "#c8e6df" : "#1C1C1E"
property int autoFailed: 0                           // 1 无法修改，2 自己关掉了
    // 复制车机屏幕程序到 U 盘（上游 1.0.0）：1 进行中，2 完成，3 无 U 盘，4 失败
    property int libraries: 0
    property int libraryDone: 0
    property int libraryCount: 0
    property int libraryKept: 0
    property int libraryCopying: 0
    // AOA / CarLife 探针（1.0.13）：0 未运行，1 探测中，2 完成，3 失败
    property int aoaState: 0
    property int aoaStage: 0        // 0 等手机，1 找到手机，2 切换中，3 已切换，4 读数据，5 结束
    property bool aoaCarLife: false // 本次测试为 CarLife 4.1 主动连接（否则为被动 AOA 探测）
    property int stickReady: 0      // 车机检测到可写外接存储（U 盘或 MTP 手机挂载的 \UH 目录）
    property int stickCount: 0      // 检测到的外接存储位置个数
    property int exportState: 0     // 0 未导出 1 已写入 2 无存储 3 写入失败（不受 CarPlay 状态覆盖）
    property int savedCount: 0      // 最近一次成功写入的存储位置个数
    property bool engLogOpen: false // 工程模式里的全屏实时日志页
    property string logTail: ""     // 车机内存里的最新日志尾部
    property string aoaSaveText: exportState===1 ? (" 日志已写入 " + savedCount + " 个存储位置（U 盘 / MTP 手机的 VoCarplay 文件夹）。") : exportState===3 ? " 保存失败：存储位置不可写。" : (stickReady ? " 可点下方“保存日志到手机”按钮随时导出。" : " 手机需切到「文件传输(MTP)」或插 U 盘才能落盘；也可打开「实时日志」直接看。")
property string aoaNoteText: running===1 || blue===1 ? "AOA / CarLife 测试：请先断开 CarPlay / 停止无线测试后再点（会占用 USB 口，不需要 U 盘）。" :
        aoaState===1 ? ((aoaCarLife ? "CarLife 测试中" : "AOA 探测中") + (aoaStage===4 ? (aoaCarLife ? "（CarLife 4.1 握手/接收数据中，最长 2 分钟）…" : "（读取手机发来的数据，30 秒）…") : aoaStage===3 ? "（手机已切换，准备读取）…" : aoaStage===1 || aoaStage===2 ? "（正在把手机切换为配件模式）…" : "（等待安卓手机）…") + " 日志会保存在车机内。") :
        aoaState===2 ? ((aoaCarLife ? "CarLife 测试结束（已收到手机数据，结果见 aoa 日志）。" : "AOA 探测完成：手机已进入配件模式。") + aoaSaveText) :
        aoaState===3 ? ((aoaCarLife ? "CarLife 测试失败：未连通或握手失败，详见 aoa 日志。" : "AOA 探测未连通：手机未进入配件模式或读取失败。") + aoaSaveText) :
        "AOA 探测 / CarLife 测试：插上安卓手机（车机原生 Android Auto 的 USB 口，手机打开 CarLife 或 CarWith 的 CarLife 兼容模式）后点按钮；探测不需要 U 盘，日志先存在车机内，之后插上 U 盘可随时导出；仅停车时测试。"
    // 无线 CarPlay：1 测试中，2 已结束，3 意外中断。blueStep：走到第几步；hotspot：1 已就绪，2 没被告知，3 打不开；
    // knocks：1 我们的应答丢了，2 手机连进来了；far：1 热点上有设备应答车机，2 在热点上找到了 iPhone，4 它同意连接
    property int blue: 0
    property int blueStep: 0
    property int blueError: 0
    property int hotspot: 0
    property int knocks: 0
    property int far: 0
    property bool eng: false               // 工程模式（隐藏入口：轻点右下角版本号 5 次）
    property string versionText: "1.0.34-vocarplay-beta5"
    property string blueGuide: "无线测试："+(blue===1 ?
        (now ? (mainPictures ? "成功，CarPlay 已在无数据线的情况下运行。" : "iPhone 已连接，等待画面。") : live ? "iPhone 断开了，可能稍后回来。" : joined ? "iPhone 已通过 Wi-Fi 连上，请解锁并允许 CarPlay。" :
         blueStep<2 ? "正在启动。" : blueStep===2 ? "请在 iPhone 上关闭再打开蓝牙。一分钟内没有反应的话，在 iPhone 上删除这台车并重新配对。" :
         blueStep<7 ? "iPhone 正在与我们通信，请稍候。" :
         blueStep===7 ? (hotspot===2 || hotspot===3 ? "请打开车机的 Wi-Fi 热点设置并开启热点。" : "iPhone 需要 Wi-Fi，正在准备车机热点。") :
         far>=4 ? "iPhone 已同意连接，请解锁并稍候。" : far>=2 ? "已在热点上找到 iPhone，正在请求它连接。" : "请确认 iPhone 已连接到车机热点，然后等待。") :
        (mainPictures ? "成功，CarPlay 已在无数据线的情况下运行。" : live ? "iPhone 已连接，但没有画面。" : joined ? "iPhone 已通过 Wi-Fi 连上，但未完成连接。" :
         blue===3 ? "意外停止了。" :
         blueStep<2 ? "车机没有让我们连入，错误码 "+blueError+"。" : blueStep===2 ? "iPhone 没有来。" :
         blueStep<5 ? "iPhone 来了，但没有接受我们。" : blueStep===5 ? "iPhone 接受了我们，但没有接受签名。" :
         blueStep===6 ? "iPhone 接受了我们，但没有请求 CarPlay。" : blueStep===7 ? "车机没有把热点交给我们。" :
         knocks===1 ? "iPhone 通过 Wi-Fi 呼叫了我们，但我们的应答没有回去。" : far>=4 ? "iPhone 同意连接，但没能连上我们。" : far>=2 ? "已在热点上找到 iPhone，但它没有同意连接。" : far===1 ? "热点上有设备应答，但没有带 CarPlay 的 iPhone。" : "热点上没有任何东西应答车机。")+(exported===1 ? " 日志已保存到 U 盘。" : " 可将日志保存到 U 盘。"))
    function zoomText() {
        return root.mapZoom === 5 ? "标准" : root.mapZoom < 5 ? (5 - root.mapZoom) + " 级更远" : (root.mapZoom - 5) + " 级更近"
    }
    function mapSummary() {
        var v = ["地图 + 导航", "仅地图", "仅导航"][root.mapView]
        var s = ["640 × 480", "720 × 540", "800 × 600", "960 × 720"][root.mapSize]
        return v + " · " + s + " · " + root.zoomText() + " · 到达时间" + (root.mapEta ? "开" : "关")
    }
    Timer { running: !!sure; interval: 5000; onTriggered: sure=0 }
    onRunningChanged: sure=0
    onShowSettingsChanged: if(root.trackSettings && root.nativeHost) root.probe(showSettings ? 30 : 31)
    signal wantsFullScreen()
    signal probe(int what)
    property bool over: running>1
    property string receiverBusyText: "另一个 CarPlay 接收器正在运行。请先关闭它的连接及随车启动，再重新连接。"
    property bool restoringResources: running===1 && step===7
    property string restoreText: problem===7 ? "原车资源仍在恢复，请勿再次连接。若持续未恢复，请停车重启车机。" : "正在归还原车仪表、音频及连接资源，请稍候。"
    property string guide: restoringResources ? restoreText : running===2 && problem===6 ? receiverBusyText : running===4 ? "接收器没有启动。" :
        running===3 ? "接收器意外停止了，请将日志保存到 U 盘。" :
        running===2 ? (problem ? "接收器无法启动。" : live ? "已断开。" : joined ? "iPhone 已加入，但没有完成连接。" : phone ? "已找到 iPhone，但没有连接上。" : "车机没有看到 iPhone。")+(exported===1 ? " 日志已保存到 U 盘。" : " 可将日志保存到 U 盘。") :
        running===1 ? (saving ? "正在保存日志，请勿拔出 U 盘。" : step<2 ? "正在准备接收器，请先不要插上 iPhone。" :
                       now ? (mainError ? "iPhone 已连接，但中控画面不工作，请停止并保存日志。" : "iPhone 已连接。") :
                       live ? "iPhone 已断开，请重新插线或停止接收器。" :
                       joined ? "iPhone 正在连接，请解锁并允许 CarPlay。" :
                       phone ? "正在呼叫 iPhone，请解锁并允许 CarPlay。" :
                               "现在请解锁 iPhone 并插上数据线。") :
        "请拔下 iPhone，然后点“连接”。"
    // 0 未到达，1 正常，2 失败
    function none(text) { return over ? text : "等待中" }
    function row(name,good,bad,yes,no) { return [name, good ? yes : bad ? no : none("未到达"), good ? 1 : bad ? 2 : 0] }
    property var rows: [
        row("车机防火墙", wall===1, wall, "已放行", "错误 "+(wall&65535)),
        row("接收器", shownToPhone===1, shownToPhone || problem, "已宣告", "错误 "+(problem || (shownToPhone&65535))),
        row("iPhone", asked>=200 && asked<300, asked, "已接听", asked===1 ? "无应答" : "拒绝："+asked),
        row("连接到我们", joined, false, "是", ""),
        row("配对", verified===1, verified===2 || paired===2, "完成", "被拒绝"),
        row("Apple 认证", chip>0 && chip<65536, chip>=65536, "已签名", "芯片未签名"),
        row("声音", sounded, false, soundKind===1 ? "音乐" : soundKind===2 ? "语音" : "已收到", ""),
        row("中控画面", mainPictures && !mainError, mainError, mainWidth+" × "+mainHeight+"   •   "+mainPictures, "错误 "+mainError),
        row("仪表地图", mapDrawn && !mapDecoder && !mapDisplay, mapDecoder || mapDisplay, "已绘制   •   "+mapDrawn, mapDisplay===11 ? "仪表图层待恢复" : mapDisplay===12 ? "仪表图层不可用" : mapDisplay===13 ? "画面已失效" : mapDisplay ? "显示错误 "+mapDisplay : "解码错误 "+(mapDecoder&65535))
    ]
    property string libraryButtonText: libraries===1 ? "正在复制屏幕程序…" + (root.libraryCount ? " " + root.libraryDone + " / " + root.libraryCount : "") : libraries===2 ? "已保存 "+libraryKept+" / "+libraryCount+" 个文件" : libraries===3 ? "未找到 U 盘（再点一次重试）" : libraries===4 ? "复制失败（再点一次重试）" : !stickReady ? "未检测到 U 盘" : "复制屏幕程序到 U 盘"
    property string autoNoteText: autoFailed===2 ? "它自己关掉了：最近两次随车启动时应用都没有打开。你可以再次开启。" :
        autoFailed ? "随车启动设置未能保存，请关闭应用后重开再试。" :
        autoStart ? "已开启（实验性）：车辆启动约一分钟后自动准备接收；下次启动后请手动打开一次本应用，之后才会保持开启。如果应用没有打开，请再重启一次车辆，或插上 U 盘并在根目录放一个名为 VoCarplay-off 的文件。" :
        "已关闭。实验性功能：开启后，插上 iPhone 时会自动打开全屏。"
    // ------- 普通用户界面（简洁版） -------
    property bool homeError: running===3 || running===4 || (running===2 && problem!==0)
    property bool disconnected: running===1 && !now && !saving && !restoringResources && session>0
    property string homeChip: restoringResources ? "停止中" : blue===1 ? "无线测试" :
        running===1 ? (now ? "已连接" : saving ? "保存中" : session>0 ? "等待重连" : "连接中") :
        running===2 ? (problem ? "未启动" : "已断开") :
        homeError ? "异常" : "未连接"
    property string homeDot: homeError || (restoringResources && problem===7) ? "#FF453A" : (running===1 && blue!==1) ? (now || session===0 ? "#30D158" : "#FFD60A") : "#FFD60A"
    property string homeTitle: restoringResources ? "正在恢复原车资源" : appHome ? (running===1 ? (saving ? "正在保存日志" : now ? "CarPlay 正在运行" : session>0 ? "已断开" : "正在连接 iPhone") : (running===2 || running===3 || running===4) ? "已断开" : "VoCarplay") : blue===1 ? "无线测试中" :
        running===1 ? (saving ? "正在保存日志" : now ? "CarPlay 已连接" : step<2 ? "正在准备" : session>0 ? "已断开" : "正在连接 iPhone") :
        running===2 ? (problem ? "无法启动" : "已断开") :
        homeError ? "连接异常" : "未连接"
    property string homeDesc: restoringResources ? restoreText : running===2 && problem===6 ? receiverBusyText : appHome ? (running===1 ? (saving ? "请勿拔出 U 盘，完成后会自动提示。" : now ? "点下方按钮回到 CarPlay，或进入设置调整仪表显示与声音输出。" : session>0 ? "数据线已断开。重新插好并解锁 iPhone 会自动恢复；也可以点下方按钮重新连接。" : "请解锁 iPhone，并允许 CarPlay 连接。") : "点下方按钮重新连接 CarPlay，或进入设置调整仪表显示与声音输出。") : blue===1 ? (blueStep===2 ? "请在 iPhone 上关闭再打开蓝牙；若一分钟内没有反应，请在 iPhone 上删除这台车后重新配对。" :
            blueStep<2 ? "请稍候，正在启动无线测试。" : blueStep<7 ? "iPhone 正在与车机通信，请稍候。" :
            blueStep===7 ? "请打开车机的 Wi-Fi 热点设置并开启热点。" :
            far>=4 ? "iPhone 已同意连接，请解锁并稍候。" : far>=2 ? "已在热点上找到 iPhone，正在请求连接。" : "请确认 iPhone 已连接到车机热点，然后等待。") :
        running===1 ? (saving ? "请勿拔出 U 盘，完成后会自动提示。" : now ? "画面、声音与仪表地图已就绪。" :
            step<2 ? "正在准备接收器，请稍候。" : session>0 ? "手机连接已断开。重新插好数据线并解锁 iPhone 会自动恢复；也可以点下方按钮重新连接。" : "请解锁 iPhone，并允许 CarPlay 连接。") :
        running===2 ? (problem ? "接收器无法启动，请重新连接；若仍不行，请打开工程模式保存日志。" :
            (live || session>0) ? "连接已断开。重新插好数据线，再点下方按钮连接。" : "已断开。插好数据线后，点下方按钮连接。") :
        homeError ? "连接意外停止，请点下方按钮重试；若仍不行，请在工程模式保存日志。" :
        "用数据线连接 iPhone，然后点下方按钮开始。"
    property string homeButtonText: restoringResources ? "正在停止" : appHome ? (running===1 && now ? "返回 CarPlay" : disconnected ? "重新连接" : running===1 ? "断开连接" : (running===2 || running===3 || running===4) ? "重新连接" : "连接 CarPlay") : blue===1 ? "改用有线连接" : disconnected ? "重新连接" : running===1 ? "断开连接" : (running===2 || running===3 || running===4) ? "重新连接" : "连接 CarPlay"
    property bool homeButtonQuiet: blue!==1 && running===1 && !(appHome && now) && !disconnected
    property string saveText: exported===1 ? "日志已保存" : exported===3 ? "日志保存失败（点此重试）" : (stickReady ? "保存日志(U盘/手机)" : "未检测到存储")
    // 车况文字：单位由车辆给出。平均油耗与瞬时油耗从 AppSettingLib（APS_UserDataSetting）读取，已是 0.1
    // 单位（carFuelTenths / carNowTenths=1），按车辆单位换算；平均油耗读不到时退回 QtVictoriaIF 的数值，按
    // 数值判断是否为 0.1 单位（L/100km、km/L 大于 30 或 mpg 大于 100 时）。续航为整数（与 Lysview 的
    // qml/Car.qml、view/gauge.c 一致）。QtVictoriaIF 的平均车速在部分车机上于 4 与 200+ km/h 之间跳动
    // （1.0.21 实车反馈），不可显示；只写入 view.log 的 raw 字段。车本身不提供当前车速。
    // 门窗/胎压与记录的“正常状态”比较
    property var carFuelUnits: ["L/100km", "km/L", "mpg", "mpg (US)"]
    property var carDistUnits: ["km", "mi"]
    property var carDoorNames: ["左前门", "右前门", "左后门", "右后门", "尾门", "左前窗", "右前窗", "左后窗", "右后窗", "天窗"]
    property var carTyreNames: ["左前", "右前", "左后", "右后"]
    property int carFuelStep: carFuelTenths ? 10 : (carAvgFuel > (carUnitFuel > 1 ? 100 : 30) ? 10 : 1)
    property int carNowStep: carNowTenths ? 10 : 1
    function carAmount(value, units, unit, step) {
        if(value <= 0 || value >= 10000 || unit < 0 || unit >= units.length) return "—"
        return (value / step).toFixed(step > 1 ? 1 : 0) + " " + units[unit]
    }
    // 磁贴标题条：只占车机给标题的 72 行（与它自己的磁贴标题一样高），一行：小图标 + 设备名称。
    Rectangle {
        objectName: "header"
        visible: !!activePane && banner>0
        // All of the part where the touches are the radio's. Icon and words stand in line with those of the radio's tiles above
        x: placeX; y: placeY-banner; width: placeWidth; height: Math.min(banner,72)
        color: "#17171d"; clip: true
        Rectangle { objectName: "logoField"; width: 72; height: parent.height; color: "#2a2c34" }
        Image { objectName: "logo"; x: 36-width/2; anchors.verticalCenter: parent.verticalCenter; width: Math.min(44,parent.height-8); height: width; smooth: true; source: "logo.png" }
        Text {
            objectName: "headerText"
            x: 88; anchors.verticalCenter: parent.verticalCenter
            width: parent.width-100-((!full && nativeHost) ? 112 : 0); elide: Text.ElideRight
            font.pixelSize: 32; color: "white"; text: root.deviceName.length ? root.deviceName : "VoCarplay"
        }
        Text {
            objectName: "headerHint"
            visible: !full && !!nativeHost
            anchors.right: parent.right; anchors.rightMargin: 24; anchors.verticalCenter: parent.verticalCenter
            font.pixelSize: 19; color: "#A7BCCA"; text: "点按全屏  ›"
        }
        MouseArea {
            anchors.fill: parent; enabled: !full && !!nativeHost
            onClicked: root.wantsFullScreen()
        }
    }
    function carList(mask, names) {
        var out = []
        for(var i = 0; i < names.length; i++) if(mask & (1 << i)) out.push(names[i])
        return out.join("、")
    }
    property string carReachText: (carReach > 0 && carReach < 10000 && carUnitDist >= 0 && carUnitDist < 2) ? (carReach + " " + carDistUnits[carUnitDist]) : "—"
    property string carFuelText: carAmount(carAvgFuel, carFuelUnits, carUnitFuel, carFuelStep)
    property string carNowText: carAmount(carFuelNow, carFuelUnits, carUnitFuel, carNowStep)
    property string carOpenText: carOpen ? (carList(carOpen, carDoorNames) + "未关") : "全部关闭"
    property string carTyreText: carTyres ? (carList(carTyres, carTyreNames) + "轮胎压力需检查") : "正常"
    // 磁贴卡片上的状态文字
    property bool tileBad: blue===3 || running===3 || running===4 || (blue!==1 && running===2 && problem!==0)
    property string tileStatus: restoringResources ? "正在恢复原车资源" : blue===1 ? "无线测试中" :
        running===1 ? (now ? "CarPlay 已连接" : saving ? "正在保存日志" : session>0 ? "已断开" : "正在连接") :
        running===2 ? (live ? "已断开" : "未连接") : running===3 || running===4 ? "接收器异常" : "未连接"
    property string tileDesc: restoringResources ? restoreText : blue===1 ? "正在测试无线 CarPlay，打开全屏可停止测试或改用有线连接。" :
        running===1 ? (now ? (appHome || showSettings ? "应用界面需全屏打开，点下方按钮继续。" : "CarPlay 正在运行，点下方按钮回到全屏。") : saving ? "正在把日志保存到 U 盘，请勿拔出。" : session>0 ? "数据线已断开，重新插好 iPhone 会自动恢复；也可点下方按钮打开全屏。" : "正在连接 iPhone，请解锁并允许 CarPlay。") :
        running===2 ? "重新插好数据线，点下方按钮打开全屏重新连接。" :
        running===3 || running===4 ? "连接异常，点下方按钮打开全屏重试或保存日志。" :
        "点下方按钮打开全屏，用数据线连接 iPhone。"
    property string tileButton: running===1 && now ? ((appHome || showSettings) ? "打开全屏  ›" : "继续 CarPlay  ›") : "打开  ›"
    Rectangle {
        id: pane
        visible: activePane || !nativeHost
        x: placeX; y: placeY-lift
        width: placeWidth || root.width; height: (placeHeight || root.height)+lift
        color: tileVideo ? "#07131d" : lift ? "#17171d" : root.cBg; radius: lift ? 26 : 0; clip: true

        // ======== 普通用户界面（简洁版） ========
        Item {
            id: simplePage
            objectName: "simplePage"
            anchors.fill: parent
            visible: !root.videoVisible && (!!full || !nativeHost) && !root.showSettings
            Rectangle {
                anchors.fill: parent; color: root.cBg
                gradient: Gradient {
                    GradientStop { position: 0.0; color: root.cBgTop }
                    GradientStop { position: 0.45; color: root.cBgMid }
                    GradientStop { position: 1.0; color: root.cBg }
                }
            }
            Text {
                id: brand
                visible: !root.showSettings
                x: 36; y: 26; font.pixelSize: 25; font.bold: true; color: root.cText
                text: "VoCarplay"
            }
            // 主页 / 设置：同一层级的标签页，不进入二级菜单
            Rectangle {
                id: tabBar
                objectName: "tabBar"
                visible: !root.showSettings
                x: brand.x + brand.width + 26; y: 20
                width: 232; height: 44; radius: 22
                color: root.cSegTrack; border.color: root.cBorder; border.width: 1
                Row {
                    anchors.centerIn: parent; spacing: 4
                    Rectangle {
                        objectName: "tabHome"
                        width: 108; height: 36; radius: 18
                        color: !root.showSettings ? root.cFill : "transparent"
                        border.color: "transparent"; border.width: 1
                        Text {
                            anchors.centerIn: parent; font.pixelSize: 20
                            font.bold: !root.showSettings
                            color: !root.showSettings ? root.cOnFill : root.cTert; text: "主页"
                        }
                        MouseArea { objectName: "tabHomeTap"; anchors.fill: parent; onClicked: root.showSettings = false }
                    }
                    Rectangle {
                        objectName: "tabSettings"
                        width: 108; height: 36; radius: 18
                        color: root.showSettings ? root.cFill : "transparent"
                        border.color: "transparent"; border.width: 1
                        Text {
                            anchors.centerIn: parent; font.pixelSize: 20
                            font.bold: root.showSettings
                            color: root.showSettings ? root.cOnFill : root.cTert; text: "设置"
                        }
                        MouseArea { objectName: "tabSettingsTap"; anchors.fill: parent; onClicked: root.showSettings = true }
                    }
                }
            }
            Rectangle {
                id: homeChipBox
                objectName: "homeChipBox"
                visible: !root.showSettings
                anchors.right: parent.right; anchors.rightMargin: 36; y: 20
                height: 44; radius: 22; width: chipRow.width + 40
                color: root.cCard; border.color: root.cBorder; border.width: 1
                Row {
                    id: chipRow; anchors.centerIn: parent; spacing: 10
                    Rectangle { width: 12; height: 12; radius: 6; anchors.verticalCenter: parent.verticalCenter; color: homeDot }
                    Text { objectName: "homeChip"; font.pixelSize: 21; color: root.cText; text: homeChip }
                }
            }
            Item {
                id: homeContent
                anchors.fill: parent
                visible: !root.showSettings
                Image {
                    id: hero
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: Math.round(parent.height * 0.09)
                    width: 136; height: 136
                    source: "../tile.png"; sourceSize: Qt.size(136, 136); smooth: true
                }
            Text {
                id: homeTitleText
                objectName: "homeTitle"
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.top: hero.bottom; anchors.topMargin: 4
                width: Math.min(parent.width - 96, 640)
                horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap
                font.pixelSize: 46; font.bold: true; color: root.cText
                text: root.homeTitle
            }
            Text {
                id: homeDescText
                objectName: "homeDesc"
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.top: homeTitleText.bottom; anchors.topMargin: 14
                width: Math.min(parent.width - 80, 640)
                horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap
                font.pixelSize: 26; lineHeight: 1.25; color: root.darkMode ? "#A7BCCA" : "#6C6C70"
                text: root.homeDesc
            }
            // 车况卡片：续航、平均油耗、瞬时油耗，以及门窗/尾门/天窗与胎压（平均车速读数不可靠，不显示）
            Rectangle {
                id: carCard
                objectName: "carCard"
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: homeButton.top; anchors.bottomMargin: 20
                width: parent.width - 96; height: 176; radius: 22
                color: root.cCard; border.color: root.cBorder; border.width: 1
                Row {
                    id: carMetrics
                    x: 22; y: 14; width: parent.width - 44
                    Repeater {
                        model: 3
                        Item {
                            width: carMetrics.width / 3; height: 62
                            Text { anchors.horizontalCenter: parent.horizontalCenter; font.pixelSize: 16; color: root.cSub; text: ["续航里程","平均油耗","瞬时油耗"][index] }
                            Text {
                                objectName: "carMetric" + index
                                anchors.horizontalCenter: parent.horizontalCenter; y: 24
                                font.pixelSize: 25; font.bold: true; color: root.cText
                                text: [root.carReachText, root.carFuelText, root.carNowText][index]
                            }
                        }
                    }
                }
                Rectangle { x: 22; y: 82; width: parent.width - 44; height: 1; color: root.cDivider }
                Text {
                    objectName: "carOpen"
                    x: 22; y: 90; width: parent.width - 44
                    font.pixelSize: 18; color: root.cBody; elide: Text.ElideRight
                    text: "门 / 窗：" + (root.carHas ? (root.carKnown ? root.carOpenText : "未记录正常状态") : "—")
                }
                Text {
                    objectName: "carTyre"
                    x: 22; y: 116; width: parent.width - 44
                    font.pixelSize: 18; color: root.carTyres ? root.cRed : root.cBody; elide: Text.ElideRight
                    text: "胎压：" + (root.carHas ? (root.carKnown ? root.carTyreText : "未记录正常状态") : "—")
                }
                Text {
                    objectName: "carNote"
                    x: 22; y: 146; width: parent.width - 44
                    font.pixelSize: 15; color: root.cSub; elide: Text.ElideRight
                    text: !root.carHas ? "未收到车辆数据" : !root.carKnown ? "在工程模式里记录一次车辆正常状态" :
                          (root.carOpen || root.carTyres) ? "与记录的车辆正常状态不一致，请检查" : "车辆状态正常"
                }
            }
            Rectangle {
                id: homeButton
                objectName: "homeButton"
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom; anchors.bottomMargin: 140
                width: parent.width - 96; height: 100; radius: 26
                color: homeButtonQuiet ? root.cPanel : root.cFill
                border.color: homeButtonQuiet ? root.cBorder : root.cFill; border.width: 2
                opacity: homeTap.pressed ? 0.85 : 1.0
                Text {
                    anchors.centerIn: parent
                    font.pixelSize: 32; font.bold: true
                    color: homeButtonQuiet ? root.cText : "#FFFFFF"
                    text: homeButtonText
                }
                MouseArea {
                    id: homeTap; anchors.fill: parent; enabled: libraries !== 1 && !restoringResources
                    onClicked: {
                        if(root.appHome && running===1 && now) root.probe(18);
                        else if(blue===1) root.probe(1);
                        else if(root.disconnected) root.probe(1);
                        else if(running===1) root.probe(3);
                        else root.probe(1);
                    }
                }
            }
            Item {
                id: footer
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom; anchors.bottomMargin: 46
                width: parent.width - 72; height: 44
                Item {
                    id: saveItem
                    anchors.verticalCenter: parent.verticalCenter; anchors.left: parent.left
                    width: saveLabel.width; height: 44
                    Text { id: saveLabel; anchors.verticalCenter: parent.verticalCenter; font.pixelSize: 20; color: root.stickReady ? root.cSub : (root.darkMode ? "#4f6573" : "#9A9AA0"); text: libraries===1 ? "正在复制屏幕程序…" + (root.libraryCount ? " " + root.libraryDone + " / " + root.libraryCount : "") : saveText }
                    MouseArea { objectName: "homeSave"; anchors.fill: parent; enabled: root.stickReady===1; onClicked: root.probe(2) }
                }
                Item {
                    id: verItem
                    anchors.verticalCenter: parent.verticalCenter; anchors.right: parent.right
                    width: verLabel.width + 24; height: 44
                    property int taps: 0
                    Timer { id: tapReset; interval: 2500; onTriggered: verItem.taps = 0 }
                    Text { id: verLabel; anchors.centerIn: parent; font.pixelSize: 18; color: root.darkMode ? "#636366" : "#8E8E93"; text: "v" + versionText }
                    MouseArea {
                        objectName: "engEntry"; anchors.fill: parent
                        onClicked: { verItem.taps++; tapReset.restart();
                            if(verItem.taps>=5) { verItem.taps=0; tapReset.stop(); root.showSettings=true; root.eng=true; root.settingsTab=2 } }
                    }
                }
            }
            }
        }

        // ======== 设置页：通用 / 仪表显示 / 测试 三个标签 ========
        Item {
            id: settingsPage
            objectName: "settingsPage"
            anchors.fill: parent
            visible: (!!full || !nativeHost) && root.showSettings
            Rectangle {
                anchors.fill: parent; color: root.cBg
                gradient: Gradient {
                    GradientStop { position: 0.0; color: root.cBgTop }
                    GradientStop { position: 0.45; color: root.cBgMid }
                    GradientStop { position: 1.0; color: root.cBg }
                }
            }
            Text {
                id: settingsTitle
                x: 36; y: 18; font.pixelSize: 32; font.bold: true; color: root.cText
                text: "设置"
            }
            Rectangle {
                objectName: "settingsDone"
                x: parent.width - 112; y: 16; width: 76; height: 46; radius: 16
                color: doneTap.pressed ? root.cRowSel : "transparent"
                Text { anchors.centerIn: parent; font.pixelSize: 20; font.bold: true; color: root.cAccent; text: "完成" }
                MouseArea {
                    id: doneTap; anchors.fill: parent
                    onClicked: { root.settingsTab = 0; root.showSettings = false; root.eng = false; root.engLogOpen = false }
                }
            }
            Text {
                id: settingsIntro
                x: 36; y: 66; width: parent.width - 72
                font.pixelSize: 15; lineHeight: 1.2; color: root.cSub
                text: "连接前或连接中都可以调整，修改会保存在车机里。"
            }
            Rectangle {
                id: settingsTabBar
                objectName: "settingsTabBar"
                x: 36; y: 96; width: parent.width - 72; height: 50; radius: 16
                color: root.cSegTrack; border.color: root.cBorder; border.width: 1
                Row {
                    anchors.fill: parent; anchors.margins: 4; spacing: 4
                    Repeater {
                        model: ["通用", "仪表显示", "测试"]
                        Rectangle {
                            objectName: "settingsTab" + index
                            width: (settingsTabBar.width - 16) / 3; height: parent.height; radius: 12
                            color: root.settingsTab === index ? root.cFill : "transparent"
                            Text {
                                anchors.centerIn: parent; width: parent.width - 12; horizontalAlignment: Text.AlignHCenter
                                fontSizeMode: Text.HorizontalFit; minimumPixelSize: 14; font.pixelSize: 19
                                font.bold: root.settingsTab === index
                                color: root.settingsTab === index ? root.cOnFill : root.cTert
                                text: modelData
                            }
                            MouseArea {
                                anchors.fill: parent
                                onClicked: { root.engLogOpen = false; root.settingsTab = index }
                            }
                        }
                    }
                }
            }
            // ---- 通用 ----
            Item {
                id: generalTab
                objectName: "generalSettings"
                visible: root.settingsTab === 0
                x: 36; y: 164; width: parent.width - 72; height: parent.height - 164
                Rectangle {
                    id: lookCard
                    width: parent.width; height: 144; radius: 24
                    color: root.cCard; border.color: root.cBorder; border.width: 1
                    Text { x: 24; y: 18; font.pixelSize: 20; font.bold: true; color: root.cText; text: "应用外观" }
                    Text { x: nightSeg.x; y: 18; font.pixelSize: 20; font.bold: true; color: root.cText; text: "CarPlay 主题" }
                    Rectangle {
                        id: lookSeg; x: 24; y: 54; width: (parent.width - 64) / 2; height: 48; radius: 14
                        color: root.cSegTrack; border.color: root.cBorder; border.width: 1
                        Row {
                            anchors.fill: parent; anchors.margins: 4; spacing: 4
                            Repeater {
                                model: ["浅色", "深色", "自适应"]
                                Rectangle {
                                    objectName: "themeOption" + index
                                    width: (lookSeg.width - 16) / 3; height: parent.height; radius: 11
                                    color: root.theme === index ? root.cFill : "transparent"
                                    Text {
                                        anchors.centerIn: parent; width: parent.width - 10; horizontalAlignment: Text.AlignHCenter
                                        fontSizeMode: Text.HorizontalFit; minimumPixelSize: 14; font.pixelSize: 18
                                        font.bold: root.theme === index
                                        color: root.theme === index ? "#FFFFFF" : root.cText; text: modelData
                                    }
                                    MouseArea { anchors.fill: parent; onClicked: root.probe(19 + index) }
                                }
                            }
                        }
                    }
                    Rectangle {
                        id: nightSeg; x: lookSeg.x + lookSeg.width + 16; y: 54; width: lookSeg.width; height: 48; radius: 14
                        color: root.cSegTrack; border.color: root.cBorder; border.width: 1
                        Row {
                            anchors.fill: parent; anchors.margins: 4; spacing: 4
                            Repeater {
                                model: ["自动", "浅色", "深色"]
                                Rectangle {
                                    objectName: "carPlayThemeOption" + index
                                    width: (nightSeg.width - 16) / 3; height: parent.height; radius: 11
                                    color: root.carPlayTheme === index ? root.cFill : "transparent"
                                    Text {
                                        anchors.centerIn: parent; width: parent.width - 10; horizontalAlignment: Text.AlignHCenter
                                        fontSizeMode: Text.HorizontalFit; minimumPixelSize: 14; font.pixelSize: 18
                                        font.bold: root.carPlayTheme === index
                                        color: root.carPlayTheme === index ? root.cOnFill : root.cText; text: modelData
                                    }
                                    MouseArea { anchors.fill: parent; onClicked: root.probe(32 + index) }
                                }
                            }
                        }
                    }
                    Text { x: 24; y: 114; font.pixelSize: 13; lineHeight: 1.3; color: root.cSub; text: "CarPlay 自动跟随车灯，iPhone 的 CarPlay 外观需设为自动。" }
                }
                Rectangle {
                    id: dashEntry
                    objectName: "settingsDashEntry"
                    y: lookCard.height + 16; width: parent.width; height: 84; radius: 24
                    color: root.cCard; border.color: root.cBorder; border.width: 1
                    Rectangle {
                        x: 24; y: 19; width: 46; height: 46; radius: 12; color: root.cSegTrack
                        Rectangle { x: 11; y: 15; width: 24; height: 16; radius: 3; color: "transparent"; border.color: root.cSub; border.width: 2 }
                        Rectangle { x: 16; y: 20; width: 12; height: 2; color: root.cSub }
                    }
                    Text { x: 86; y: 16; font.pixelSize: 20; font.bold: true; color: root.cText; text: "仪表显示" }
                    Text {
                        x: 86; y: 48; width: parent.width - 86 - 56; horizontalAlignment: Text.AlignLeft
                        elide: Text.ElideRight; fontSizeMode: Text.HorizontalFit; minimumPixelSize: 14
                        font.pixelSize: 14; color: root.cSub
                        text: root.libraries === 1 ? "正在复制屏幕程序…" : root.mapSummary()
                    }
                    Text { anchors.right: parent.right; anchors.rightMargin: 22; anchors.verticalCenter: parent.verticalCenter; font.pixelSize: 24; color: root.cTert; text: "›" }
                    MouseArea { anchors.fill: parent; enabled: root.libraries !== 1; onClicked: root.settingsTab = 1 }
                }
                Rectangle {
                    id: soundCard
                    y: dashEntry.y + dashEntry.height + 16; width: parent.width; height: 292; radius: 24
                    color: root.cCard; border.color: root.cBorder; border.width: 1
                    Text { x: 24; y: 18; font.pixelSize: 20; font.bold: true; color: root.cText; text: "CarPlay 声音输出" }
                    Text { anchors.right: parent.right; anchors.rightMargin: 24; y: 22; font.pixelSize: 14; color: root.cSub; text: "连接后生效" }
                    Column {
                        x: 24; y: 50; width: parent.width - 48; spacing: 4
                        Repeater {
                            model: 3
                            Rectangle {
                                objectName: "audioRoute" + index
                                property int routeValue: index
                                width: parent.width; height: 46; radius: 12
                                color: root.audioRoute === routeValue ? root.cFill : root.cCard
                                border.color: root.audioRoute === routeValue ? root.cFill : root.cBorder; border.width: 1
                                Rectangle {
                                    x: 16; anchors.verticalCenter: parent.verticalCenter
                                    width: 20; height: 20; radius: 10; color: "transparent"
                                    border.color: root.audioRoute === routeValue ? "#FFFFFF" : root.cTert; border.width: 2
                                    Rectangle { anchors.centerIn: parent; visible: root.audioRoute === routeValue; width: 8; height: 8; radius: 4; color: "#FFFFFF" }
                                }
                                Text {
                                    x: 48; y: 3; width: parent.width - 64; horizontalAlignment: Text.AlignLeft
                                    elide: Text.ElideRight; fontSizeMode: Text.HorizontalFit; minimumPixelSize: 14; font.pixelSize: 16
                                    color: root.audioRoute === routeValue ? root.cOnFill : root.cText
                                    text: index === 0 ? "原车导航音频" : index === 1 ? "媒体音频" : "语音助手音频"
                                }
                                Text {
                                    x: 48; y: 24; width: parent.width - 64; font.pixelSize: 11; lineHeight: 1.1
                                    elide: Text.ElideRight
                                    color: root.audioRoute === routeValue ? "#E6F0FF" : root.cSub
                                    text: index === 0 ? "音乐走媒体音量，导航播报走原车导航通道，音量可分别调节" :
                                          index === 1 ? "音乐和导航都作为媒体声音播放，走媒体音频通道（默认）" : "走语音助手通道（Voice Output）"
                                }
                                MouseArea { anchors.fill: parent; onClicked: root.probe(15 + index) }
                            }
                        }
                    }
                    Rectangle { x: 24; y: 204; width: parent.width - 48; height: 1; color: root.cDivider }
                    Text {
                        id: audioDuckLabel
                        objectName: "audioDuckLabel"
                        x: 24; y: 210; width: parent.width - 48; horizontalAlignment: Text.AlignLeft
                        fontSizeMode: Text.HorizontalFit; minimumPixelSize: 14
                        font.pixelSize: 14; color: root.cSub
                        text: "导航播报时压低媒体音量"
                    }
                    Rectangle {
                        id: audioDuckSeg
                        x: 24; y: 232; width: parent.width - 48; height: 44; radius: 14
                        color: root.cSegTrack; border.color: root.cBorder; border.width: 1
                        Row {
                            anchors.fill: parent; anchors.margins: 4; spacing: 4
                            Repeater {
                                model: ["不压低", "轻微", "标准", "深度"]
                                Rectangle {
                                    objectName: "audioDuck" + index
                                    width: (audioDuckSeg.width - 20) / 4; height: parent.height; radius: 11
                                    color: root.audioDuck === index ? root.cFill : "transparent"
                                    Text {
                                        anchors.centerIn: parent; width: parent.width - 8; horizontalAlignment: Text.AlignHCenter
                                        fontSizeMode: Text.HorizontalFit; minimumPixelSize: 14
                                        font.pixelSize: 17; font.bold: root.audioDuck === index
                                        color: root.audioDuck === index ? root.cOnFill : root.cTert; text: modelData
                                    }
                                    MouseArea { anchors.fill: parent; onClicked: root.probe(25 + index) }
                                }
                            }
                        }
                    }
                }
            }
            // ---- 仪表显示 ----
            Item {
                id: dashTab
                objectName: "dashTab"
                visible: root.settingsTab === 1
                x: 36; y: 164; width: parent.width - 72; height: parent.height - 164
                Flickable {
                    id: dashScroll
                    objectName: "dashScroll"
                    anchors.top: parent.top; width: parent.width; height: parent.height - 80
                    contentWidth: width; contentHeight: dashCards.height
                    clip: true; boundsBehavior: Flickable.StopAtBounds; flickableDirection: Flickable.VerticalFlick
                    Item {
                        id: dashCards
                        width: dashScroll.width; height: zoomCard.y + zoomCard.height + 8
                        Rectangle {
                            id: showCard
                            width: parent.width; height: 104; radius: 24
                            color: root.cCard; border.color: root.cBorder; border.width: 1
                            Text { x: 24; y: 16; width: 200; horizontalAlignment: Text.AlignLeft; fontSizeMode: Text.HorizontalFit; minimumPixelSize: 14; font.pixelSize: 20; font.bold: true; color: root.cText; text: "显示内容" }
                            Text { anchors.right: parent.right; anchors.rightMargin: 24; y: 20; width: 260; horizontalAlignment: Text.AlignRight; fontSizeMode: Text.HorizontalFit; minimumPixelSize: 14; font.pixelSize: 14; color: root.cSub; text: "下次连接生效" }
                            Rectangle {
                                id: showSeg; x: 24; y: 44; width: parent.width - 48; height: 48; radius: 14
                                color: root.cSegTrack; border.color: root.cBorder; border.width: 1
                                Row {
                                    anchors.fill: parent; anchors.margins: 4; spacing: 4
                                    Repeater {
                                        model: ["地图 + 导航", "仅地图", "仅导航"]
                                        Rectangle {
                                            objectName: "mapViewOption" + index
                                            width: (showSeg.width - 16) / 3; height: parent.height; radius: 11
                                            color: root.mapView === index ? root.cFill : "transparent"
                                            Text {
                                                anchors.centerIn: parent; width: parent.width - 10; horizontalAlignment: Text.AlignHCenter
                                                fontSizeMode: Text.HorizontalFit; minimumPixelSize: 14
                                                font.pixelSize: 17; font.bold: root.mapView === index
                                                color: root.mapView === index ? root.cOnFill : root.cText; text: modelData
                                            }
                                            MouseArea { anchors.fill: parent; enabled: root.libraries !== 1; onClicked: root.probe(256 + index) }
                                        }
                                    }
                                }
                            }
                        }
                        Rectangle {
                            id: sideCard
                            y: showCard.y + showCard.height + 16; width: parent.width; height: 104; radius: 24
                            color: root.cCard; border.color: root.cBorder; border.width: 1
                            Text { x: 24; y: 16; width: 200; horizontalAlignment: Text.AlignLeft; fontSizeMode: Text.HorizontalFit; minimumPixelSize: 14; font.pixelSize: 20; font.bold: true; color: root.cText; text: "导航提示位置" }
                            Text { anchors.right: parent.right; anchors.rightMargin: 24; y: 20; width: 240; horizontalAlignment: Text.AlignRight; fontSizeMode: Text.HorizontalFit; minimumPixelSize: 14; font.pixelSize: 14; color: root.cSub; text: root.mapView !== 1 ? "地图 + 导航 / 仅导航" : "仅地图不显示提示" }
                            Rectangle {
                                id: sideSeg; x: 24; y: 44; width: parent.width - 48; height: 48; radius: 14
                                color: root.cSegTrack; border.color: root.cBorder; border.width: 1
                                Row {
                                    anchors.fill: parent; anchors.margins: 4; spacing: 4
                                    Repeater {
                                        model: ["自动", "左侧", "右侧", "顶部"]
                                        Rectangle {
                                            objectName: "mapSideOption" + index
                                            width: (sideSeg.width - 20) / 4; height: parent.height; radius: 11
                                            opacity: root.mapView !== 1 && root.libraries !== 1 ? 1 : 0.45
                                            color: root.mapSide === index && root.mapView !== 1 ? root.cFill : "transparent"
                                            Text {
                                                anchors.centerIn: parent; width: parent.width - 10; horizontalAlignment: Text.AlignHCenter
                                                fontSizeMode: Text.HorizontalFit; minimumPixelSize: 14
                                                font.pixelSize: 17; font.bold: root.mapSide === index && root.mapView !== 1
                                                color: font.bold ? root.cOnFill : root.cText; text: modelData
                                            }
                                            MouseArea { anchors.fill: parent; enabled: root.libraries !== 1 && root.mapView !== 1; onClicked: root.probe(256 + 16 + index) }
                                        }
                                    }
                                }
                            }
                        }
                        Rectangle {
                            id: etaCard
                            y: sideCard.y + sideCard.height + 16; width: parent.width; height: 76; radius: 24
                            color: root.cCard; border.color: root.cBorder; border.width: 1
                            Text { x: 24; y: 16; width: 200; horizontalAlignment: Text.AlignLeft; fontSizeMode: Text.HorizontalFit; minimumPixelSize: 14; font.pixelSize: 20; font.bold: true; color: root.cText; text: "到达剩余时间" }
                            Text { x: 24; y: 42; width: parent.width - 124; horizontalAlignment: Text.AlignLeft; fontSizeMode: Text.HorizontalFit; minimumPixelSize: 14; font.pixelSize: 13; lineHeight: 1.2; color: root.cSub; text: "在地图上显示预计到达时间" }
                            Rectangle {
                                objectName: "mapEtaSwitch"
                                anchors.right: parent.right; anchors.rightMargin: 24; y: 18; width: 64; height: 38; radius: 19
                                opacity: root.libraries !== 1 ? 1 : 0.45
                                color: root.mapEta ? root.cGreen : root.cSwitchOff
                                Rectangle { x: root.mapEta ? 29 : 3; y: 3; width: 32; height: 32; radius: 16; color: "white" }
                                MouseArea { anchors.fill: parent; enabled: root.libraries !== 1; onClicked: root.probe(256 + 32 + (root.mapEta ? 0 : 1)) }
                            }
                        }
                        Rectangle {
                            id: songCard
                            y: etaCard.y + etaCard.height + 16; width: parent.width; height: 104; radius: 24
                            color: root.cCard; border.color: root.cBorder; border.width: 1
                            Text { x: 24; y: 16; font.pixelSize: 20; font.bold: true; color: root.cText; text: "地图下方音乐信息" }
                            Text { anchors.right: parent.right; anchors.rightMargin: 24; y: 20; font.pixelSize: 14; color: root.cSub; text: "立即生效" }
                            Rectangle {
                                id: songSeg
                                x: 24; y: 44; width: parent.width - 48; height: 48; radius: 14
                                color: root.cSegTrack; border.color: root.cBorder; border.width: 1
                                Row {
                                    anchors.fill: parent; anchors.margins: 4; spacing: 4
                                    Repeater {
                                        model: ["关闭", "切歌时", "始终显示"]
                                        Rectangle {
                                            objectName: "mapSongOption" + index
                                            width: (songSeg.width - 16) / 3; height: parent.height; radius: 11
                                            color: root.mapSong === index ? root.cFill : "transparent"
                                            Text { anchors.centerIn: parent; font.pixelSize: 17; font.bold: root.mapSong === index; color: root.mapSong === index ? root.cOnFill : root.cText; text: modelData }
                                            MouseArea { anchors.fill: parent; enabled: root.libraries !== 1; onClicked: root.probe(256 + 80 + index) }
                                        }
                                    }
                                }
                            }
                        }
                        Rectangle {
                            id: sizeCard
                            y: songCard.y + songCard.height + 16; width: parent.width; height: 104; radius: 24
                            color: root.cCard; border.color: root.cBorder; border.width: 1
                            Text { x: 24; y: 16; width: 200; horizontalAlignment: Text.AlignLeft; fontSizeMode: Text.HorizontalFit; minimumPixelSize: 14; font.pixelSize: 20; font.bold: true; color: root.cText; text: "分辨率" }
                            Text { anchors.right: parent.right; anchors.rightMargin: 24; y: 20; width: 240; horizontalAlignment: Text.AlignRight; fontSizeMode: Text.HorizontalFit; minimumPixelSize: 14; font.pixelSize: 14; color: root.cSub; text: "下次连接生效" }
                            Rectangle {
                                id: sizeSeg; x: 24; y: 44; width: parent.width - 48; height: 48; radius: 14
                                color: root.cSegTrack; border.color: root.cBorder; border.width: 1
                                Row {
                                    anchors.fill: parent; anchors.margins: 4; spacing: 4
                                    Repeater {
                                        model: ["640 × 480", "720 × 540", "800 × 600", "960 × 720"]
                                        Rectangle {
                                            objectName: "mapSizeOption" + index
                                            width: (sizeSeg.width - 20) / 4; height: parent.height; radius: 11
                                            color: root.mapSize === index ? root.cFill : "transparent"
                                            Text {
                                                anchors.centerIn: parent; width: parent.width - 10; horizontalAlignment: Text.AlignHCenter
                                                fontSizeMode: Text.HorizontalFit; minimumPixelSize: 14
                                                font.pixelSize: 17; font.bold: root.mapSize === index
                                                color: root.mapSize === index ? root.cOnFill : root.cText; text: modelData
                                            }
                                            MouseArea { anchors.fill: parent; enabled: root.libraries !== 1; onClicked: root.probe(256 + 48 + index) }
                                        }
                                    }
                                }
                            }
                        }
                        Rectangle {
                            id: zoomCard
                            y: sizeCard.y + sizeCard.height + 16; width: parent.width; height: 132; radius: 24
                            color: root.cCard; border.color: root.cBorder; border.width: 1
                            Text { x: 24; y: 16; width: 240; horizontalAlignment: Text.AlignLeft; fontSizeMode: Text.HorizontalFit; minimumPixelSize: 14; font.pixelSize: 20; font.bold: true; color: root.cText; text: "地图显示范围" }
                            Text { anchors.right: parent.right; anchors.rightMargin: 24; y: 20; width: 240; horizontalAlignment: Text.AlignRight; fontSizeMode: Text.HorizontalFit; minimumPixelSize: 14; font.pixelSize: 14; color: root.cSub; text: "− 更远，+ 更近" }
                            Rectangle {
                                objectName: "mapZoomOut"
                                x: 24; y: 44; width: 48; height: 44; radius: 14
                                color: zoomOutTap.pressed ? root.cRowSel : root.cSegTrack
                                opacity: root.mapZoom > 0 && root.libraries !== 1 ? 1 : 0.45
                                border.color: root.cBorder; border.width: 1
                                Text { anchors.centerIn: parent; font.pixelSize: 26; color: root.cText; text: "−" }
                                MouseArea { id: zoomOutTap; anchors.fill: parent; enabled: root.libraries !== 1 && root.mapZoom > 0; onClicked: root.probe(256 + 64 + root.mapZoom - 1) }
                            }
                            Rectangle {
                                objectName: "mapZoomIn"
                                x: parent.width - width - 24; y: 44; width: 48; height: 44; radius: 14
                                color: zoomInTap.pressed ? root.cRowSel : root.cSegTrack
                                opacity: root.mapZoom < 10 && root.libraries !== 1 ? 1 : 0.45
                                border.color: root.cBorder; border.width: 1
                                Text { anchors.centerIn: parent; font.pixelSize: 26; color: root.cText; text: "+" }
                                MouseArea { id: zoomInTap; anchors.fill: parent; enabled: root.libraries !== 1 && root.mapZoom < 10; onClicked: root.probe(256 + 64 + root.mapZoom + 1) }
                            }
                            Text {
                                anchors.horizontalCenter: parent.horizontalCenter; y: 54; width: 260; horizontalAlignment: Text.AlignHCenter
                                fontSizeMode: Text.HorizontalFit; minimumPixelSize: 14
                                font.pixelSize: 20; font.bold: root.mapZoom !== 5
                                color: root.mapZoom === 5 ? root.cSub : root.cText; text: root.zoomText()
                            }
                            Row {
                                objectName: "mapZoomDots"
                                anchors.horizontalCenter: parent.horizontalCenter; y: 92; spacing: 2
                                Repeater {
                                    model: 11
                                    Item {
                                        objectName: "mapZoomDot" + index
                                        width: 22; height: 28
                                        Rectangle { anchors.centerIn: parent; width: 8; height: 8; radius: 4; color: index === root.mapZoom ? root.cFill : root.cBorder }
                                        MouseArea { anchors.fill: parent; enabled: root.libraries !== 1; onClicked: root.probe(256 + 64 + index) }
                                    }
                                }
                            }
                        }
                    }
                }
                Rectangle {
                    objectName: "settingsReset"
                    anchors.right: parent.right; anchors.bottom: parent.bottom; anchors.bottomMargin: 26
                    width: 104; height: 44; radius: 14
                    color: resetTap.pressed ? root.cRowSel : root.cCard
                    border.color: root.cBorder; border.width: 1
                    opacity: root.libraries !== 1 ? 1 : 0.45
                    Text { anchors.centerIn: parent; font.pixelSize: 15; font.bold: true; color: root.cAccent; text: "恢复默认" }
                    MouseArea {
                        id: resetTap; anchors.fill: parent; enabled: root.libraries !== 1
                        onClicked: {
                            root.probe(256)
                            root.probe(256 + 16 + 3)
                            root.probe(256 + 32 + 1)
                            root.probe(256 + 48 + 3)
                            root.probe(256 + 64 + 5)
                            root.probe(256 + 80 + 2)
                        }
                    }
                }
            }
            // ---- 测试 ----
            Item {
                id: testTab
                objectName: "engPage"
                visible: root.settingsTab === 2
                x: 36; y: 164; width: parent.width - 72; height: parent.height - 164
                Flickable {
                    id: testScroll
                    objectName: "testScroll"
                    anchors.top: parent.top; width: parent.width; height: parent.height - 76
                    contentWidth: width; contentHeight: testContent.height
                    flickableDirection: Flickable.VerticalFlick
                    clip: true; interactive: contentHeight > height
                    boundsBehavior: Flickable.StopAtBounds
                    Item {
                        id: testContent
                        width: testScroll.width; height: childrenRect.height
                Text {
                    id: help
                    x: 0; y: 0; width: parent.width
                    wrapMode: Text.WordWrap; font.pixelSize: 16; lineHeight: 1.3; color: running===3 || running===4 ? root.cAmber : root.cText
                    text: blue ? blueGuide : guide
                }
                Item {
                    id: statusGrid
                    objectName: "statusGrid"
                    anchors.top: help.bottom; anchors.topMargin: 10
                    width: parent.width; height: 3 * 52 + 2 * 6
                    Repeater {
                        model: 9
                        Rectangle {
                            x: (index % 3) * 228
                            y: Math.floor(index / 3) * 58
                            width: 220; height: 52; radius: 16
                            color: root.cCard; border.color: root.cBorder; border.width: 1
                            Text {
                                x: 14; y: 6; width: parent.width - 28; elide: Text.ElideRight
                                font.pixelSize: 13; color: root.cSub; text: rows[index][0]
                            }
                            Text {
                                objectName: "row" + index
                                x: 14; y: 24; width: parent.width - 28; horizontalAlignment: Text.AlignLeft; elide: Text.ElideRight
                                font.pixelSize: 16; font.bold: true
                                color: [root.cTert, root.cAccent, root.cAmber][rows[index][2]]; text: rows[index][1]
                            }
                        }
                    }
                }
                Text {
                    id: autoNote
                    objectName: "autoNote"
                    x: 0; anchors.top: statusGrid.bottom; anchors.topMargin: 8; width: parent.width
                    wrapMode: Text.WordWrap; font.pixelSize: 13; lineHeight: 1.3; color: autoFailed ? root.cAmber : root.cTert
                    elide: Text.ElideRight; maximumLineCount: 2
                    text: root.autoNoteText
                }
                Row {
                    id: extras
                    x: 0; anchors.top: autoNote.bottom; anchors.topMargin: 10; width: parent.width; spacing: 12
                    Rectangle {
                        objectName: "autoSwitch"
                        width: 224; height: 54; radius: 16; color: root.cRowSel; border.color: root.cBorder; border.width: 1
                        Text { x: 16; anchors.verticalCenter: parent.verticalCenter; font.pixelSize: 18; color: root.cText; text: "随车启动" }
                        Rectangle {
                            anchors.right: parent.right; anchors.rightMargin: 14; anchors.verticalCenter: parent.verticalCenter
                            width: 56; height: 32; radius: 16; color: autoStart ? root.cAccent : root.cSwitchOff
                            Rectangle { x: autoStart ? 27 : 3; y: 3; width: 26; height: 26; radius: 13; color: "white" }
                        }
                        MouseArea { anchors.fill: parent; enabled: libraries!==1; onClicked: root.probe(autoStart ? 8 : 7) }
                    }
                    Rectangle {
                        objectName: "button4"
                        width: parent.width - 236; height: 54; radius: 16; color: copyTap.enabled ? (root.darkMode ? "#c9b8ff" : root.cFill) : root.cSwitchOff
                        Text {
                            anchors.centerIn: parent; width: parent.width - 24; horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight
                            font.pixelSize: 17; color: copyTap.enabled ? (root.darkMode ? "#000000" : "#FFFFFF") : root.cTert
                            text: root.libraryButtonText
                        }
                        MouseArea { id: copyTap; anchors.fill: parent; enabled: running!==1 && blue!==1 && libraries!==1 && stickReady===1; onClicked: root.probe(6) }
                    }
                }
                Row {
                    id: extras2
                    x: 0; anchors.top: extras.bottom; anchors.topMargin: 10; width: parent.width; spacing: 12
                    Rectangle {
                        objectName: "carNormal"
                        width: (parent.width - 36) / 4; height: 54; radius: 16
                        color: carTap.pressed ? root.cSwitchOff : (root.carKnown ? root.cRowSel : root.cCard)
                        border.color: root.carKnown ? root.cAccent : root.cBorder; border.width: 1
                        Text {
                            anchors.centerIn: parent; width: parent.width - 14; horizontalAlignment: Text.AlignHCenter
                            font.pixelSize: 15; color: root.cText; elide: Text.ElideRight
                            text: root.carKnown ? "已记录正常状态" : (root.carRecorded===2 ? "记录失败，重试" : "记录车况正常状态")
                        }
                        MouseArea { id: carTap; anchors.fill: parent; enabled: libraries!==1; onClicked: root.probe(11) }
                    }
                    Rectangle {
                        objectName: "aoaButton"
                        width: (parent.width - 36) / 4; height: 54; radius: 16
                        color: !aoaTap.enabled ? root.cSwitchOff : aoaTap.pressed ? root.cSwitchOff : (aoaState===1 ? root.cRowSel : root.cCard)
                        border.color: aoaState===1 ? root.cAccent : root.cBorder; border.width: 1
                        Text {
                            anchors.centerIn: parent; width: parent.width - 14; horizontalAlignment: Text.AlignHCenter
                            font.pixelSize: 15; color: !aoaTap.enabled ? root.cTert : root.cText; elide: Text.ElideRight
                            text: aoaState===1 ? (root.aoaCarLife ? "CarLife 中…" : "AOA 中…") : "AOA 探测"
                        }
                        MouseArea { id: aoaTap; anchors.fill: parent; enabled: libraries!==1 && aoaState!==1 && running!==1 && blue!==1; onClicked: { root.aoaCarLife = false; root.probe(12) } }
                    }
                    Rectangle {
                        objectName: "carlifeButton"
                        width: (parent.width - 36) / 4; height: 54; radius: 16
                        color: !clTap.enabled ? root.cSwitchOff : clTap.pressed ? root.cSwitchOff : (aoaState===1 && root.aoaCarLife ? root.cRowSel : root.cCard)
                        border.color: aoaState===1 && root.aoaCarLife ? root.cAccent : root.cBorder; border.width: 1
                        Text {
                            anchors.centerIn: parent; width: parent.width - 14; horizontalAlignment: Text.AlignHCenter
                            font.pixelSize: 15; color: !clTap.enabled ? root.cTert : root.cText; elide: Text.ElideRight
                            text: aoaState===1 && root.aoaCarLife ? "CarLife 中…" : "CarLife 测试"
                        }
                        MouseArea { id: clTap; anchors.fill: parent; enabled: libraries!==1 && aoaState!==1 && running!==1 && blue!==1; onClicked: { root.aoaCarLife = true; root.probe(22) } }
                    }
                    Rectangle {
                        objectName: "engLogButton"
                        width: (parent.width - 36) / 4; height: 54; radius: 16
                        color: logTap.pressed ? root.cSwitchOff : root.cRowSel
                        border.color: root.cAccent; border.width: 1
                        Text { anchors.centerIn: parent; font.pixelSize: 15; color: root.cText; text: "实时日志 ›" }
                        MouseArea { id: logTap; anchors.fill: parent; onClicked: root.engLogOpen = true }
                    }
                }
                Row {
                    id: extras3
                    x: 0; anchors.top: extras2.bottom; anchors.topMargin: 10; width: parent.width; spacing: 12
                    Rectangle {
                        objectName: "tileSwitch"
                        width: (parent.width - 12) / 2; height: 56; radius: 16; color: root.cRowSel; border.color: resizeEnabled ? root.cAccent : root.cBorder; border.width: 1
                        opacity: tileTap.enabled ? 1 : 0.5
                        Text { x: 16; anchors.verticalCenter: parent.verticalCenter; font.pixelSize: 17; color: root.cText; text: "半屏实时画面（实验）" }
                        Rectangle {
                            anchors.right: parent.right; anchors.rightMargin: 14; anchors.verticalCenter: parent.verticalCenter
                            width: 56; height: 32; radius: 16; color: resizeEnabled ? root.cAccent : root.cSwitchOff
                            Rectangle { x: resizeEnabled ? 27 : 3; y: 3; width: 26; height: 26; radius: 13; color: "white" }
                        }
                        MouseArea { id: tileTap; anchors.fill: parent; enabled: running!==1 && blue!==1 && libraries!==1; onClicked: root.probe(resizeEnabled ? 24 : 23) }
                    }
                    Rectangle {
                        objectName: "fpsSwitch"
                        width: (parent.width - 12) / 2; height: 56; radius: 16; color: root.cRowSel; border.color: fpsBadge ? root.cAccent : root.cBorder; border.width: 1
                        opacity: libraries!==1 ? 1 : 0.5
                        Text { x: 16; anchors.verticalCenter: parent.verticalCenter; font.pixelSize: 17; color: root.cText; text: "帧率角标（实验性）" }
                        Rectangle {
                            anchors.right: parent.right; anchors.rightMargin: 14; anchors.verticalCenter: parent.verticalCenter
                            width: 56; height: 32; radius: 16; color: fpsBadge ? root.cAccent : root.cSwitchOff
                            Rectangle { x: fpsBadge ? 27 : 3; y: 3; width: 26; height: 26; radius: 13; color: "white" }
                        }
                        MouseArea { anchors.fill: parent; enabled: libraries!==1; onClicked: root.probe(29) }
                    }
                }
                Text {
                    id: tileNote
                    x: 0; anchors.top: extras3.bottom; anchors.topMargin: 10; width: parent.width
                    wrapMode: Text.WordWrap; font.pixelSize: 14; lineHeight: 1.3; color: root.cSub
                    text: "开启后，车机主页展开 CarPlay 时可显示半屏实时画面；关闭时显示连接状态卡片。重新连接后生效。"
                }
                Text {
                    id: carNormalNote
                    objectName: "carNormalNote"
                    x: 0; anchors.top: tileNote.bottom; anchors.topMargin: 12; width: parent.width
                    wrapMode: Text.WordWrap; font.pixelSize: 14; lineHeight: 1.3; color: root.cSub
                    text: root.carKnown ? "车况正常状态：已记录；之后门窗或胎压偏离时会标出。" : "车况正常状态：未记录。车辆通电、门窗全关且胎压正常时，点上方按钮记录一次。"
                }
                Text {
                    id: aoaNote
                    objectName: "aoaNote"
                    x: 0; anchors.top: carNormalNote.bottom; anchors.topMargin: 6; width: parent.width
                    wrapMode: Text.WordWrap; font.pixelSize: 14; lineHeight: 1.3; color: aoaState===3 ? root.cAmber : root.cSub
                    text: root.aoaNoteText
                }
                Text {
                    id: stickNote
                    objectName: "stickNote"
                    x: 0; anchors.top: aoaNote.bottom; anchors.topMargin: 6; width: parent.width
                    wrapMode: Text.WordWrap; font.pixelSize: 14; lineHeight: 1.3; color: stickReady ? root.cText : root.cSub
                    text: "存储：" + (stickReady ? ("已连 " + root.stickCount + " 个位置，保存时全部写入") : "无 U盘/MTP手机（切文件传输模式可直存手机）")
                }
                Text {
                    id: license
                    objectName: "licenseNote"
                    x: 0; anchors.top: stickNote.bottom; anchors.topMargin: 6; width: parent.width
                    wrapMode: Text.WordWrap; font.pixelSize: 12; lineHeight: 1.3; color: root.cSub
                    text: "基于 Lasse Heitgres 的 LIVI（https://github.com/f-io/LIVI），GPL-3.0，不提供任何担保。"
                }
                Item { anchors.top: license.bottom; width: parent.width; height: 10 }
                    }
                }
                Rectangle {
                    objectName: "testBarDivider"
                    anchors.bottom: engButtons.top; anchors.bottomMargin: 6
                    x: 0; width: parent.width; height: 1; color: root.cDivider
                }
                Row {
                    id: engButtons
                    objectName: "engButtons"
                    anchors.bottom: parent.bottom; anchors.bottomMargin: 10; x: 0; width: parent.width; spacing: 12
                    Repeater {
                        model: 4
                        Rectangle {
                            objectName: "button"+index
                            width: (parent.width - 36) / 4; height: 56; radius: 18
                            color: !tap.enabled ? root.cSwitchOff : index===3 ? (root.darkMode ? "#8fc7ff" : "#B9E0FF") : index===2 ? (sure ? "#ff9b8a" : root.cTert) : index ? (root.darkMode ? "#ffe494" : "#FFE08A") : root.cAccent
                            Text {
                                anchors.centerIn: parent; width: parent.width - 12; horizontalAlignment: Text.AlignHCenter
                                elide: Text.ElideRight; font.pixelSize: index===1 ? 16 : 18; color: tap.enabled ? "#1C1C1E" : root.cTert
                                text: index===3 ? (blue===1 ? "停止测试" : "无线测试") : index===2 ? (sure ? "确认清除？" : ["清除数据","数据已清除","部分未清除","接收器尚未停止"][wiped]) : index ? (exportState===1 ? ("已存 " + savedCount + " 处") : exportState===3 ? "保存失败·重试" : (stickReady ? "保存日志到手机" : "保存日志")) : blue===1 ? "改用有线" : running===1 ? "停止" : running ? "重新连接" : "连接"
                            }
                            MouseArea {
                                id: tap; anchors.fill: parent
                                enabled: index===0 ? !restoringResources : index===1 ? libraries!==1 : index===3 ? !restoringResources && (running!==1 || blue===1) : index===2 ? blue!==1 && running!==1 : running!==1 || step>1
                                onClicked: {
                                    if(index===3) root.probe(5);
                                    else if(index!==2) root.probe(index ? 2 : blue===1 ? 1 : running===1 ? 3 : 1);
                                    else if(sure) { sure=0; root.probe(4) }
                                    else sure=1;
                                }
                            }
                        }
                    }
                }
                Rectangle {
                    id: engLogPage
                    objectName: "engLogPage"
                    z: 50
                    visible: root.engLogOpen
                    anchors.fill: parent
                    color: root.cBg
                    Text { x: 0; y: 0; font.pixelSize: 22; font.bold: true; color: root.cText; text: "实时日志（车机内存直出）" }
                    Rectangle {
                        objectName: "engLogBack"
                        anchors.right: parent.right; y: 0; width: 132; height: 40; radius: 12
                        color: root.cRowSel; border.color: root.cBorder; border.width: 1
                        Text { anchors.centerIn: parent; font.pixelSize: 16; color: root.cText; text: "‹ 返回测试页" }
                        MouseArea { anchors.fill: parent; onClicked: root.engLogOpen = false }
                    }
                    Text {
                        id: logStore
                        x: 0; y: 44; width: parent.width; wrapMode: Text.WordWrap; font.pixelSize: 13; lineHeight: 1.3
                        color: stickCount ? root.cText : root.cAmber
                        text: stickCount ? ("存储：检测到 " + root.stickCount + " 个位置（U 盘 / MTP 手机），保存时全部写入各自的 VoCarplay 文件夹。") : "存储：未检测到手机 MTP / U盘。手机请切到「文件传输(MTP)」模式。"
                    }
                    Rectangle {
                        x: 0; y: 80; width: parent.width; height: parent.height - 226; radius: 14; color: root.cLogBg; border.color: root.cBorder; border.width: 1
                        Flickable {
                            id: logFlick
                            anchors.fill: parent; anchors.margins: 10
                            contentWidth: width; contentHeight: logText.height
                            flickableDirection: Flickable.VerticalFlick
                            clip: true
                            onContentHeightChanged: contentY = Math.max(0, contentHeight - height)
                            Text {
                                id: logText
                                width: logFlick.width; wrapMode: Text.WrapAnywhere
                                font.pixelSize: 13; lineHeight: 1.3; color: root.cLogText
                                text: root.logTail.length ? root.logTail : "（等待车机日志输出…）"
                            }
                        }
                    }
                    Text {
                        id: logExportNote
                        x: 0; anchors.bottom: engLogSave.top; anchors.bottomMargin: 8; width: parent.width; wrapMode: Text.WordWrap; font.pixelSize: 12; lineHeight: 1.3
                        color: (root.exportState===3 || root.exportState===2) ? root.cAmber : root.cText
                        text: root.exportState===1 ? ("已写入 " + root.savedCount + " 个存储位置。手机「文件管理」进 VoCarplay 文件夹看最新 .txt。") :
                              root.exportState===2 ? "未找到可写存储：手机 USB 用途切到「文件传输/MTP」或插 U 盘后，再点下方保存。" :
                              root.exportState===3 ? "存储位置写入失败：请换 U 盘或重插手机后再试。" :
                              "探测结束会自动写入已挂载的存储；若结束时手机还在配件模式，10 秒后会自动补写一次（手机退回 MTP 即可收到）。"
                    }
                    Rectangle {
                        id: engLogSave
                        objectName: "engLogSave"
                        anchors.bottom: parent.bottom; anchors.bottomMargin: 12
                        x: 0; width: parent.width; height: 56; radius: 14
                        color: saveLogTap.pressed ? root.cSwitchOff : root.cAccent
                        Text {
                            anchors.centerIn: parent; width: parent.width - 20; horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight
                            font.pixelSize: 18; color: "#000000"
                            text: stickCount ? ("立即保存日志（写入全部 " + root.stickCount + " 个位置）") : "立即保存日志（未检测到存储，点此检查）"
                        }
                        MouseArea { id: saveLogTap; anchors.fill: parent; enabled: libraries!==1; onClicked: root.probe(2) }
                    }
                }
            }
            // 通用页的断开按钮（连接中才有意义）
            Rectangle {
                objectName: "settingsDisconnect"
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: settingsNote.top; anchors.bottomMargin: 12
                width: 240; height: 52; radius: 16
                visible: root.running === 1 && root.blue !== 1 && root.settingsTab === 0
                color: discTap.pressed ? root.cSwitchOff : root.cPanel
                border.color: root.cBorder; border.width: 2
                Text { anchors.centerIn: parent; font.pixelSize: 19; color: root.cText; text: "断开 CarPlay" }
                MouseArea { id: discTap; anchors.fill: parent; onClicked: root.probe(3) }
            }
            Text {
                id: settingsNote
                objectName: "settingsNote"
                x: 36; anchors.bottom: parent.bottom; anchors.bottomMargin: 18
                visible: root.settingsTab !== 2
                width: root.settingsTab === 1 ? parent.width - 72 - 120 : parent.width - 72
                wrapMode: Text.WordWrap; font.pixelSize: 13; lineHeight: 1.3; color: root.cSub
                text: root.settingsTab === 1 ? "仪表布局、分辨率和显示范围在重新连接后生效。支持地图缩放命令的 App 也可即时调整。" :
                                              "声音输出在下次播放声音时生效；播报时压低幅度立即生效。"
            }
        }

        // The host draws the phone's picture over this, whole screen only.
        Rectangle {
            objectName: "carplay"
            x: Math.floor((parent.width-width)/2); y: tileVideo ? videoY+lift : 0
            width: tileVideo ? videoWidth : parent.width; height: tileVideo ? videoHeight : parent.height
            visible: root.videoVisible; z: 1; color: "black"
            Text { anchors.centerIn: parent; visible: root.mainPictures === 0; font.pixelSize: 26; color: root.cTert; text: "等待画面" }
            // As Qt 5.1 has it. It says nothing of a finger that leaves while there are more than maximumTouchPoints,
            // so all of them are let in and the third is left out here.
            MultiPointTouchArea {
                id: finger; objectName: "fingers"
                anchors.fill: parent; enabled: !!full || !!tileVideo
                minimumTouchPoints: 1; maximumTouchPoints: 10
                property var slots: ({})                 // which of the two a touch is
                // One number for one finger: x, y, 1 down and 3 moves, and which of the two it is.
                function tell(points,bits) {
                    for(var i=0;i<points.length;i++) {
                        var p=points[i], id=p.pointId;
                        if(slots[id]===undefined) {
                            var used=0;
                            for(var k in slots) used|=1<<slots[k];
                            if(!bits || used===3) continue;
                            slots[id]=used&1;
                        }
                        var rows=tileVideo ? 504 : 856;
                        var x=Math.max(0,Math.min(touchWide-1,Math.floor(p.x*touchWide/width))), y=Math.max(0,Math.min(rows-1,Math.floor(p.y*rows/height)));
                        root.probe(0x1000000+x+y*1024+bits*0x100000+slots[id]*0x800000);
                        if(!bits) delete slots[id];
                    }
                }
                onPressed: tell(touchPoints,1)
                onUpdated: tell(touchPoints,3)
                onReleased: tell(touchPoints,0)
                onCanceled: tell(touchPoints,0)
            }
        }
        // Without a live picture in the tile, a touch opens the whole screen; the live picture above takes the touches itself.
        MouseArea { anchors.fill: parent; z: tileVideo ? 0 : 3; enabled: !full && !tileVideo && !!nativeHost; onClicked: root.wantsFullScreen() }
    }
    // 磁贴：不画手机画面，改为一张说明卡片，点整张卡片打开全屏。
    Rectangle {
        id: tileCard
        objectName: "tileCard"
        visible: !full && placeWidth > 0 && (!tileVideo || root.appHome || root.showSettings || !root.playing)
        x: placeX; y: placeY-lift; width: placeWidth || root.width; height: (placeHeight || root.height)+lift
        color: "transparent"
        Rectangle {
            id: tileSurface
            objectName: "tileSurface"
            anchors.fill: parent; radius: 22
            gradient: Gradient {
                GradientStop { position: 0.0; color: root.darkMode ? "#10283A" : "#FFFFFF" }
                GradientStop { position: 1.0; color: root.darkMode ? "#0A1A27" : "#F2F2F7" }
            }
            border.color: root.cBorder; border.width: 2
            clip: true
            Image {
                objectName: "tileIcon"
                source: "../tile.png"
                visible: root.banner < 1
                x: 56; y: 42; width: 84; height: 84; sourceSize: Qt.size(84, 84); smooth: true
            }
            Rectangle { visible: root.banner < 1; x: 152; y: 48; width: 12; height: 12; radius: 6; color: tileBad ? "#FFD60A" : "#30D158" }
            Text {
                visible: root.banner < 1
                x: 172; y: 24; font.pixelSize: 34; font.bold: true; color: root.cText; text: root.deviceName.length ? root.deviceName : "VoCarplay"
            }
            Text {
                x: 154; y: root.banner > 0 ? 28 : 88; font.pixelSize: 24; color: tileBad ? root.cRed : root.cAccent; text: tileStatus
            }
            Text {
                x: 56; y: root.banner > 0 ? 72 : 152; width: parent.width - 112; font.pixelSize: 24; color: root.cBody
                elide: Text.ElideRight; text: tileDesc
            }
            Rectangle {
                objectName: "tileOpen"
                x: 40; y: parent.height - 98; width: parent.width - 80; height: 64; radius: 16; color: "#0A84FF"
                Text {
                    anchors.centerIn: parent; font.pixelSize: 26; font.bold: true; color: "#FFFFFF"; text: tileButton
                }
            }
        }
        MouseArea {
            anchors.fill: parent; enabled: !full && !!nativeHost
            onClicked: root.wantsFullScreen()
        }
    }
}
