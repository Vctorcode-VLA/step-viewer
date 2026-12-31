// 全部颜色、尺寸和字号。电脑布局以阶段 3 的界面效果图为准，手机布局以它自己的效果图为准；其他 QML 文件不写死颜色和尺寸
pragma Singleton

import QtQuick
import StepViewer

QtObject {
    readonly property bool dark: Application.styleHints.colorScheme === Qt.ColorScheme.Dark
    readonly property bool phone: AppSettings.phoneLayout // 手机布局。写成 phone ? 手机值 : 电脑值
    readonly property bool hoverEffects: !phone // 光标停在控件上时变样子；手机上没有光标

    // ------------------------------------------------------------ 颜色
    readonly property color bg: dark ? "#17191D" : "#F1F3F5"
    readonly property color surface: dark ? "#1F2227" : "#FFFFFF"
    readonly property color surface2: dark ? "#272B32" : "#F4F5F7"
    readonly property color surface3: dark ? "#323741" : "#E8EBEF"
    readonly property color border: dark ? "#2E333B" : "#E1E4E9"
    readonly property color borderStrong: dark ? "#464D58" : "#C9CED6"
    readonly property color text: dark ? "#E6E8EC" : "#1B1F25"
    readonly property color text2: dark ? "#A3ABB7" : "#5B6470"
    readonly property color text3: dark ? "#737B88" : "#8B93A0"
    readonly property color danger: dark ? "#F0766A" : "#C93A2E"
    readonly property color dangerSoft: dark ? "#3A2523" : "#FBECEA"
    readonly property color viewportTop: dark ? "#2D323A" : "#F4F6F9"
    readonly property color viewportBottom: dark ? "#15171A" : "#D3D8DF"
    readonly property color accentText: dark ? "#0F1722" : "#FFFFFF"
    readonly property color shadow: dark ? Qt.rgba(0, 0, 0, 0.55) : Qt.rgba(20 / 255, 28 / 255, 40 / 255, 0.16)
    readonly property color shadowNear: dark ? Qt.rgba(0, 0, 0, 0.4) : Qt.rgba(20 / 255, 28 / 255, 40 / 255, 0.10)
    readonly property color scrim: dark ? Qt.rgba(0, 0, 0, 0.45) : Qt.rgba(20 / 255, 28 / 255, 40 / 255, 0.28)

    // 测量里 X、Y、Z 三个方向
    readonly property color axisX: dark ? "#F0776B" : "#D0483C"
    readonly property color axisY: dark ? "#5CC98A" : "#2F9E5B"
    readonly property color axisZ: dark ? "#6FA5F7" : "#2F6FDB"

    // 强调色预设：浅色主题、深色主题
    readonly property var accents: [
        { key: "blue", name: "钢蓝", light: "#2563C9", dark: "#6CA0F6" },
        { key: "teal", name: "青绿", light: "#0B7F78", dark: "#3CC5B8" },
        { key: "amber", name: "琥珀", light: "#B85C0A", dark: "#F2A14A" },
        { key: "violet", name: "靛紫", light: "#6A4FC4", dark: "#A896F7" },
        { key: "rose", name: "玫红", light: "#BF3A6B", dark: "#F083A9" },
        { key: "graphite", name: "石墨", light: "#4B5563", dark: "#AEB6C2" }
    ]
    readonly property color accent: {
        const preset = accents.find(item => item.key === AppSettings.accent) ?? accents[0]
        return dark ? preset.dark : preset.light
    }
    readonly property color accentTreeSelected: Qt.alpha(accent, 0.13)
    // 装配树选中的行。电脑上加深，左边另有一条强调色；手机上保持原样
    readonly property color assemblyRowSelected: phone ? accentTreeSelected : Qt.alpha(accent, 0.22)
    readonly property color accentMatch: Qt.alpha(accent, 0.26) // 搜索匹配的字的底色
    readonly property color chipBorder: Qt.alpha(text, 0.25)
    readonly property color accentRowSelected: Qt.alpha(accent, 0.11)
    readonly property color accentCardSelected: Qt.alpha(accent, 0.09)
    readonly property color accentFocusRing: Qt.alpha(accent, 0.22)
    readonly property color accentDrop: Qt.tint(surface, Qt.alpha(accent, 0.08))
    readonly property color dangerBorder: Qt.alpha(danger, 0.45)
    readonly property color iconButtonColor: phone ? text : text2
    readonly property color iconButtonDisabledColor: phone ? borderStrong : text3

    // 路径按本机的写法显示
    function nativePath(path) {
        return Qt.platform.os === "windows" ? path.replace(/\//g, "\\") : path
    }

    // ------------------------------------------------------------ 字号
    readonly property int fontTiny: 11
    readonly property int fontSmall: phone ? 13 : 12
    readonly property int fontBody: phone ? 15 : 13
    readonly property int fontDoc: 14
    readonly property int fontTitle: phone ? 17 : 15
    readonly property int fontCaption: 12 // 单位、来源说明、匹配数
    readonly property int fontMarkLabel: 12 // 模型上的数值标签，MeasureTool 按它的尺寸算偏移，两种布局要一样
    readonly property int fontCompactSegment: phone ? 15 : 12
    readonly property int fontIsolateLabel: phone ? 14 : 13
    readonly property int fontEmptyText: 13
    readonly property int fontResultPrimary: phone ? 18 : 15 // 测量的主要结果
    readonly property int lineBody: phone ? 21 : 19
    readonly property int lineSmall: 17
    readonly property string monoFont: Qt.platform.os === "windows" ? "Consolas" : "monospace"

    // ------------------------------------------------------------ 间距和圆角
    readonly property int space2: 2
    readonly property int space4: 4
    readonly property int space6: 6
    readonly property int space8: 8
    readonly property int space10: 10
    readonly property int space12: 12
    readonly property int space14: 14
    readonly property int space16: 16
    readonly property int space18: 18
    readonly property int space20: 20

    readonly property int lineWidth: 1
    readonly property int radiusSmall: 4
    readonly property int radiusItem: 5
    readonly property int radiusControl: 6
    readonly property int radiusSegment: 7
    readonly property int radiusGroup: 8
    readonly property int radiusMenu: 9
    readonly property int radiusCard: 10

    // ------------------------------------------------------------ 阴影
    readonly property int shadowOffset: dark ? 14 : 12
    readonly property int shadowBlur: dark ? 36 : 32
    readonly property int shadowNearOffset: 1
    readonly property int shadowNearBlur: 2
    readonly property int shadowNearPanelBlur: 3

    // ------------------------------------------------------------ 控件尺寸
    readonly property int controlHeight: phone ? 44 : 32
    readonly property int smallControlHeight: phone ? 40 : 28
    readonly property int smallIconButton: 24
    readonly property int buttonPadding: phone ? 15 : 13 // 效果图的 14 或 12 加 1 像素边框
    readonly property int iconSize: 18
    readonly property int iconSmall: 14
    readonly property int iconBig: 28
    readonly property int iconDrop: 32
    readonly property int iconHuge: 44
    readonly property real iconStroke: 1.7
    readonly property real iconDotStroke: 2.6
    readonly property int progressHeight: 4
    readonly property int scrollBarWidth: phone ? 4 : 6
    readonly property int scrollBarMargin: phone ? 3 : 2
    readonly property int touchHeight: 48 // 手机上可点范围的高，控件画得矮时上下多出的部分也能点

    readonly property int iconButtonSize: phone ? 48 : 32
    readonly property int iconButtonIconSize: phone ? 22 : 18
    readonly property int iconButtonInset: phone ? 5 : 0 // 底色比可点范围每边小多少
    readonly property int iconButtonRadius: phone ? 8 : 6
    readonly property int buttonHeight: phone ? 40 : 32
    readonly property int buttonIconGap: phone ? 7 : 6
    readonly property int compactControlHeight: phone ? 40 : 26 // 剖切条里的分段选择、滑块和数值框
    readonly property int segmentIconWidth: phone ? 44 : 32
    readonly property int segmentIconSize: phone ? 20 : 18
    readonly property int inputPadding: phone ? 13 : 8 // 手机上是效果图的 12 加 1 像素边框

    // ------------------------------------------------------------ 只用于手机：顶栏和工具按钮
    readonly property int topBarHeight: 56 // 含底部的分隔线
    readonly property int topBarLandscapeHeight: 52
    readonly property int topBarPadding: 4
    readonly property int topBarTitleIndent: 12 // 没有返回按钮时标题的左边距
    readonly property int fontBarTitle: 16
    readonly property int fontPageTitle: 20
    readonly property int barTitleLine: 21
    readonly property int pageTitleLine: 26
    readonly property int barSubtitleLine: 16
    readonly property int barDividerHeight: 24
    readonly property int barDividerMargin: 4
    readonly property int bottomBarHeight: 60 // 含顶部的分隔线
    readonly property int topBarToolWidth: 58
    readonly property int toolPillWidth: 52
    readonly property int toolPillHeight: 30
    readonly property int topBarPillWidth: 48
    readonly property int topBarPillHeight: 26
    readonly property int toolIconSize: 22
    readonly property int fontToolLabel: 11
    readonly property int toolLabelLine: 15
    readonly property int toolLabelGap: 2

    // ------------------------------------------------------------ 只用于手机：选择条、提示条和视图定向
    readonly property int selectionBarHeight: 56
    readonly property int selectionBarMaxWidth: 344
    readonly property int selectionBarEndPadding: 6
    readonly property int selectionNameMargin: 10
    readonly property int selectionActionSize: 48 // 高和最小宽
    readonly property int selectionActionPadding: 3
    readonly property int selectionActionGap: 1
    readonly property int selectionActionIconSize: 22
    readonly property int selectionToggleWidth: 50 // “透明”和“取消透明”同宽，切换时其他按钮不动
    readonly property int hiddenBarHeight: 44
    readonly property int viewCellWidth: 76
    readonly property int viewCellHeight: 48

    // ------------------------------------------------------------ 只用于手机：文件库页
    readonly property int folderChipHeight: 44 // 新建文件夹的虚线框也是这个高和宽
    readonly property int folderChipIconSize: 20
    readonly property var folderChipDashes: [4, 3] // 虚线框的长度是线宽的倍数
    readonly property int sortRowHeight: 44 // “文件 N”和排序按钮一行
    readonly property int phoneCardGap: 12
    readonly property int phoneCardMinWidth: 150 // 再窄就多不出一列；最少 2 列
    readonly property int phoneCardMetaTop: 9 // 缩略图和名称之间
    readonly property int phoneCardMetaHeight: 58
    readonly property int phoneCardProgressWidth: 96
    readonly property int cardMoreInset: 7 // ⋯ 画成 34，可点 48
    readonly property int cardMoreIconSize: 20
    readonly property int phoneRowHeight: 64
    readonly property int phoneRowThumbWidth: 52
    readonly property int phoneRowThumbHeight: 40
    readonly property int phoneRowImageWidth: 42
    readonly property int phoneRowImageHeight: 32

    // ------------------------------------------------------------ 只用于手机：设置页
    readonly property int accentTouchSize: 44 // 强调色圆点的可点范围，选中的环画在它的边上
    readonly property int accentTouchDot: 28
    readonly property int settingsLegendDot: 9
    readonly property real settingsHintLineHeight: 1.55
    readonly property int settingsButtonIndent: 19 // “清理缓存”和上面的说明文字对齐
    readonly property int statStepLine: 18 // “上次解析”里各步用时的行高
    readonly property int copiedDuration: 2000 // “复制”变成“已复制”多久

    // ------------------------------------------------------------ 只用于手机：面板区
    readonly property int sheetColumnWidth: 300 // 横屏左边一列，含右边的分隔线
    readonly property real treeSheetFraction: 0.55 // 竖屏装配树半高时占顶栏和底部工具栏之间的比例
    readonly property int measureViewMinHeight: 160 // 竖屏时测量面板至少给视图留这么高
    readonly property int measureTitleIconSize: 22
    readonly property int measureColumnSpacing: 24 // 竖屏时两列之间

    // ------------------------------------------------------------ 窗口和页面
    readonly property int windowWidth: 1280
    readonly property int windowHeight: 800
    readonly property int windowMinWidth: 940
    readonly property int windowMinHeight: 600
    readonly property int toolbarHeight: 52
    readonly property int separatorHeight: 20

    readonly property int sideWidth: 236
    readonly property int machiningPanelWidth: 320 // 加工区一栏，只用于电脑
    readonly property int treeItemHeight: phone ? 48 : 32
    readonly property int treeIndent: 18
    readonly property int usageBarHeight: 6
    readonly property int usageBarBigHeight: 8
    readonly property int legendDot: 7

    readonly property int searchWidth: phone ? 210 : 230
    readonly property int compactSearchHeight: 40 // 只用于手机：横屏顶栏和装配树面板里的搜索框
    readonly property int searchPadding: phone ? 13 : 10
    readonly property int searchIconSize: phone ? 20 : 18
    readonly property int searchIconGap: phone ? 10 : 8
    readonly property int searchClearSize: phone ? 40 : 24
    readonly property int searchClearIconSize: phone ? 16 : 18
    readonly property int searchClearMargin: phone ? 1 : 4 // 随 searchClearSize 定：手机上图标离右沿 13
    readonly property int crumbMaxWidth: 220

    readonly property int folderTileWidth: 220
    readonly property int folderTileHeight: 56
    readonly property int cardMinWidth: 210
    readonly property int cardGap: 14
    readonly property real thumbAspect: 10 / 16
    readonly property real thumbImageWidth: 0.80
    readonly property real thumbImageHeight: 0.82
    readonly property int cardMetaHeight: 56
    readonly property int cardProgressWidth: 120
    readonly property int cardCheckSize: 20 // 只用于电脑：多选时卡片左上角的对勾标记
    readonly property int cardCheckInset: 8
    // 只用于电脑：拖动文件或装配树的行时跟着光标的示意块
    readonly property int dragGhostWidth: 150
    readonly property int dragGhostHeight: 44
    readonly property int dragGhostOffset: 10 // 离光标多远
    readonly property int dragGhostLayerOffset: 4 // 多个时后面每层错开多少
    readonly property int dragGhostBadgeSize: 20
    readonly property int dragGhostBadgeOverhang: 8

    readonly property int rowHeight: 44
    readonly property int rowHeadHeight: 34
    readonly property int rowThumbColumn: 52
    readonly property int rowSizeColumn: 110
    readonly property int rowDateColumn: 170
    readonly property int rowMoreColumn: 40
    readonly property int rowThumbWidth: 40
    readonly property int rowThumbHeight: 30
    readonly property int rowImageWidth: 32
    readonly property int rowImageHeight: 24

    readonly property int menuWidth: phone ? 216 : 190
    readonly property int menuItemHeight: phone ? 48 : 32
    readonly property int menuPadding: phone ? 7 : 6 // 效果图的 6 或 5 加 1 像素边框
    readonly property int menuEntryPadding: phone ? 12 : 9
    readonly property int menuEntryGap: phone ? 12 : 10
    readonly property int menuIconSize: phone ? 20 : 18
    readonly property int popupPageMargin: 8 // 只用于手机：菜单、提示和弹窗离页面边至少这么多

    readonly property int dialogWidth: phone ? 328 : 400
    readonly property int dialogTopPadding: phone ? 20 : 18 // 这两个不含边框
    readonly property int dialogBottomPadding: phone ? 14 : 16
    readonly property int dialogFooterGap: phone ? 20 : 18
    readonly property int dialogInputGap: phone ? 16 : 14
    readonly property int dialogButtonMinWidth: phone ? 72 : 0
    // 只用于手机：带输入框的弹窗离页面顶边的距离，给键盘让出位置。页面比 inputDialogPageHeight 矮时紧靠顶边
    readonly property int inputDialogTop: 96
    readonly property int inputDialogPageHeight: 480
    readonly property int settingsWidth: 560
    readonly property int unavailableWidth: 520
    readonly property int settingsLabelWidth: 76
    readonly property int pickerMaxHeight: phone ? 288 : 260
    readonly property int accentDot: 18
    readonly property int accentDotRing: 26

    // ------------------------------------------------------------ 装配树
    readonly property int assemblyPanelWidth: 280
    readonly property int assemblyRowHeight: phone ? 48 : 28
    readonly property int assemblyIndent: 16
    readonly property int assemblyRowSelectedBarWidth: phone ? 0 : 3 // 选中行左边的色条，0 表示没有
    readonly property int assemblyIconSize: phone ? 18 : 16
    readonly property int chipSize: phone ? 14 : 12
    readonly property int chipRadius: 3
    readonly property real chipHiddenOpacity: 0.3
    readonly property int matchRadius: 2
    readonly property int treeTwistySize: phone ? 16 : 14
    readonly property int treeRowGap: phone ? 8 : 6
    readonly property int treeRowEndPadding: phone ? 0 : 2
    readonly property int treeEyeSize: phone ? 48 : 24
    readonly property int treeEyeIconSize: phone ? 20 : 16
    readonly property int panelFooterHeight: 40
    readonly property int emptyMatchPadding: 28
    readonly property int smallButtonHeight: phone ? 36 : 26
    readonly property int smallButtonPadding: phone ? 11 : 10 // 效果图的 10 或 9 加 1 像素边框
    readonly property int isolateLabelMaxWidth: 260
    readonly property int isolateBarPadding: phone ? 3 : 5 // 这两个不含边框
    readonly property int isolateBarEndPadding: phone ? 4 : 5
    readonly property int tooltipDelay: 600
    readonly property int tooltipLinger: 1500 // 只用于手机：长按出现的提示在松开后再留多久

    // ------------------------------------------------------------ 剖切条
    readonly property int compactSegmentWidth: phone ? 48 : 28
    readonly property int compactSegmentHeight: phone ? 36 : 22
    readonly property int sliderWidth: 180 // 滑块头中心能走的长度
    readonly property int sliderThumbSize: phone ? 24 : 14
    readonly property real sliderThumbBorder: 1.5
    readonly property int numberBoxWidth: phone ? 104 : 92
    readonly property int unitGap: 5 // 数字和单位之间

    // ------------------------------------------------------------ 测量面板
    readonly property int measurePanelWidth: 264
    readonly property int measurePanelPadding: 12
    readonly property int measureRowHeight: phone ? 30 : 26 // 标题行和所选对象的行
    readonly property int resultHeight: phone ? 28 : 24
    readonly property int resultPrimaryHeight: phone ? 36 : 30
    readonly property int resultUnitWidth: 22
    readonly property int resultGap: 5 // 名称、数值、单位之间
    readonly property int swatchSize: 8
    readonly property int swatchRadius: 2
    readonly property int swatchGap: 7
    readonly property int tagHeight: 18
    readonly property int tagPadding: 7
    readonly property int hintLine: 18

    // ------------------------------------------------------------ 模型上的测量标记。MeasureTool 里标记的偏移按序号和标签的尺寸定
    readonly property real dimensionWidth: 1.5
    readonly property real guideWidth: 1 // 延伸线和轴线
    readonly property real measureEdgeWidth: 3 // 所选和悬停的边
    readonly property real componentWidth: 2.3 // X、Y、Z 三段分量
    readonly property real measureHoverOpacity: 0.55
    readonly property var extensionDashes: [4, 2] // 虚线和点划线的长度是线宽的倍数
    readonly property var axisDashes: [8, 2, 2, 2]
    readonly property int measureDotSize: 7
    readonly property real measureDotBorder: 1.5
    readonly property int badgeSize: 18
    readonly property int valueLabelHeight: 20
    readonly property int valueLabelPadding: 6

    // ------------------------------------------------------------ 选中零件在视图里的显示（只用于电脑）
    readonly property real occludedHighlightOpacity: 0.28 // 被别的零件挡住的部分透出的强调色
    readonly property int axesLength: 56 // 轴与屏幕平行时从原点到箭头尖的长度
    readonly property real axesLineWidth: 2
    readonly property real axesLineHaloWidth: 5 // 垫在线下面的底色描边
    readonly property int axesArrowLength: 11
    readonly property int axesArrowWidth: 8
    readonly property real axesArrowHaloWidth: 3
    readonly property real axesHaloOpacity: 0.85
    readonly property int axesFontSize: 12
    readonly property int axesLetterGap: 10 // 箭头尖到字母中心
    readonly property int axesOriginRadius: 3
    readonly property real axesOriginBorder: 1.5

    // ------------------------------------------------------------ 加工区（只用于电脑）
    readonly property int machiningViewerHeaderHeight: 44 // 查看页里这一栏头部的高；文件库页里与工具栏等高
    readonly property int machiningFooterHeight: 36
    readonly property int zoneTitleHeight: 36
    readonly property int zoneTextIndent: 28 // 标签与加工区名称对齐
    readonly property int zoneTagHeight: 20
    readonly property int zoneDropBorder: 2 // 拖动经过时
    readonly property var zoneHintDashes: [3, 3] // 虚线框的长度是线宽的倍数
    readonly property int zoneHintPadding: 14
    readonly property int zoneMenuWidth: 224
    readonly property int machiningItemMinHeight: 46 // 放得下名称和一行小字，悬停时出现“添加备注”不改变行高
    readonly property int machiningThumbWidth: 36
    readonly property int machiningThumbHeight: 28
    readonly property int machiningImageWidth: 30
    readonly property int machiningImageHeight: 22
    readonly property int quantityWidth: 44
    readonly property int noteFieldHeight: 24
    readonly property int machiningEmptyPadding: 28
    readonly property int machiningDialogWidth: 640 // 清单和导出的核对
    readonly property int optionColumnGap: 18
    readonly property int optionRowHeight: 32
    readonly property int exportRowHeight: 40
    readonly property int exportNameWidth: 170
    readonly property int tickSize: 18
    readonly property real tickBorder: 1.5

    readonly property int hudTop: 14
    readonly property int loadingWidth: 440
    readonly property int bannerMaxWidth: 640
    readonly property int emptyHeight: 236
    readonly property int emptyButtonGap: phone ? 20 : 14
    readonly property int dropBorder: 2
    readonly property int noticeDuration: 5000
}
