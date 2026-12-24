// 全部颜色、尺寸和字号。取值以阶段 3 的界面效果图为准，其他 QML 文件不写死颜色和尺寸
pragma Singleton

import QtQuick
import StepViewer

QtObject {
    readonly property bool dark: Application.styleHints.colorScheme === Qt.ColorScheme.Dark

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
    readonly property color accentMatch: Qt.alpha(accent, 0.26) // 搜索匹配的字的底色
    readonly property color chipBorder: Qt.alpha(text, 0.25)
    readonly property color accentRowSelected: Qt.alpha(accent, 0.11)
    readonly property color accentCardSelected: Qt.alpha(accent, 0.09)
    readonly property color accentFocusRing: Qt.alpha(accent, 0.22)
    readonly property color accentDrop: Qt.tint(surface, Qt.alpha(accent, 0.08))
    readonly property color dangerBorder: Qt.alpha(danger, 0.45)

    // 路径按本机的写法显示
    function nativePath(path) {
        return Qt.platform.os === "windows" ? path.replace(/\//g, "\\") : path
    }

    // ------------------------------------------------------------ 字号
    readonly property int fontTiny: 11
    readonly property int fontSmall: 12
    readonly property int fontBody: 13
    readonly property int fontDoc: 14
    readonly property int fontTitle: 15
    readonly property int lineBody: 19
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
    readonly property int controlHeight: 32
    readonly property int smallControlHeight: 28
    readonly property int smallIconButton: 24
    readonly property int buttonPadding: 13 // 效果图的 12 加 1 像素边框
    readonly property int iconSize: 18
    readonly property int iconSmall: 14
    readonly property int iconBig: 28
    readonly property int iconDrop: 32
    readonly property int iconHuge: 44
    readonly property real iconStroke: 1.7
    readonly property real iconDotStroke: 2.6
    readonly property int progressHeight: 4
    readonly property int scrollBarWidth: 6

    // ------------------------------------------------------------ 窗口和页面
    readonly property int windowWidth: 1280
    readonly property int windowHeight: 800
    readonly property int windowMinWidth: 940
    readonly property int windowMinHeight: 600
    readonly property int toolbarHeight: 52
    readonly property int separatorHeight: 20

    readonly property int sideWidth: 236
    readonly property int treeItemHeight: 32
    readonly property int treeIndent: 18
    readonly property int usageBarHeight: 6
    readonly property int usageBarBigHeight: 8
    readonly property int legendDot: 7

    readonly property int searchWidth: 230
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

    readonly property int menuWidth: 190
    readonly property int menuItemHeight: 32
    readonly property int menuPadding: 6 // 效果图的 5 加 1 像素边框

    readonly property int dialogWidth: 400
    readonly property int settingsWidth: 560
    readonly property int unavailableWidth: 520
    readonly property int settingsLabelWidth: 76
    readonly property int pickerMaxHeight: 260
    readonly property int accentDot: 18
    readonly property int accentDotRing: 26

    // ------------------------------------------------------------ 装配树
    readonly property int assemblyPanelWidth: 280
    readonly property int assemblyRowHeight: 28
    readonly property int assemblyIndent: 16
    readonly property int assemblyIconSize: 16
    readonly property int chipSize: 12
    readonly property int chipRadius: 3
    readonly property real chipHiddenOpacity: 0.3
    readonly property int matchRadius: 2
    readonly property int panelFooterHeight: 40
    readonly property int emptyMatchPadding: 28
    readonly property int smallButtonHeight: 26
    readonly property int smallButtonPadding: 10 // 效果图的 9 加 1 像素边框
    readonly property int isolateLabelMaxWidth: 260
    readonly property int tooltipDelay: 600

    // ------------------------------------------------------------ 剖切条，条内控件高 smallButtonHeight
    readonly property int compactSegmentWidth: 28
    readonly property int compactSegmentHeight: 22
    readonly property int sliderWidth: 180 // 滑块头中心能走的长度
    readonly property int sliderThumbSize: 14
    readonly property real sliderThumbBorder: 1.5
    readonly property int numberBoxWidth: 92
    readonly property int unitGap: 5 // 数字和单位之间

    // ------------------------------------------------------------ 测量面板
    readonly property int measurePanelWidth: 264
    readonly property int measurePanelPadding: 12
    readonly property int measureRowHeight: 26 // 标题行和所选对象的行
    readonly property int resultHeight: 24
    readonly property int resultPrimaryHeight: 30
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

    readonly property int hudTop: 14
    readonly property int loadingWidth: 440
    readonly property int bannerMaxWidth: 640
    readonly property int emptyHeight: 236
    readonly property int dropBorder: 2
    readonly property int noticeDuration: 5000
}
