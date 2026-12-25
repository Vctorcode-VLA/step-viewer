// 手机的设置页：主题、强调色、数据占用和清理缓存、上次解析的统计，底部是版本号。手机上没有数据目录
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import StepViewer

Item {
    id: root

    required property FileLibrary library
    required property ParseStats parseStats
    property bool landscape: false
    signal backRequested()

    onVisibleChanged: {
        if (visible)
            content.contentY = 0
    }

    component Field: Item {
        property alias text: labelText.text

        width: parent.width
        height: Theme.space16 + labelText.height + Theme.space8

        AppText {
            id: labelText
            y: Theme.space16
            color: Theme.text2
            font.pixelSize: Theme.fontSmall
        }
    }

    component Divider: Item {
        width: parent.width
        height: Theme.space18 + Theme.lineWidth + Theme.space16

        Rectangle {
            y: Theme.space18
            width: parent.width
            height: Theme.lineWidth
            color: Theme.border
        }
    }

    component UsageRow: Item {
        id: usageRow

        property color dot
        property string name
        property string description
        property string amount

        width: parent.width
        height: Theme.space14 + texts.height

        Rectangle {
            anchors { left: parent.left; verticalCenter: texts.verticalCenter }
            width: Theme.settingsLegendDot
            height: width
            radius: width / 2
            color: usageRow.dot
        }
        Column {
            id: texts
            anchors {
                left: parent.left
                leftMargin: Theme.settingsLegendDot + Theme.space10
                right: amountText.left
                rightMargin: Theme.space10
                bottom: parent.bottom
            }

            AppText {
                height: Theme.lineBody
                text: usageRow.name
                font.weight: Font.DemiBold
            }
            AppText {
                width: parent.width
                wrapMode: Text.Wrap
                text: usageRow.description
                color: Theme.text3
                font.pixelSize: Theme.fontSmall
            }
        }
        AppText {
            id: amountText
            anchors { right: parent.right; verticalCenter: texts.verticalCenter }
            text: usageRow.amount
            color: Theme.text2
        }
    }

    Rectangle {
        anchors.fill: parent
        color: Theme.surface
    }

    PhoneTopBar {
        id: topBar
        anchors { left: parent.left; right: parent.right; top: parent.top }
        height: root.landscape ? Theme.topBarLandscapeHeight : Theme.topBarHeight
        title: "设置"
        largeTitle: true
        onBackRequested: root.backRequested()
    }

    Flickable {
        id: content
        anchors { left: parent.left; right: parent.right; top: topBar.bottom; bottom: parent.bottom }
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        contentWidth: width
        contentHeight: column.y + column.height + Theme.space16
        ScrollBar.vertical: ScrollThumb {}

        Column {
            id: column
            x: Theme.space16
            y: Theme.space4
            width: content.width - 2 * Theme.space16

            Field { text: "主题" }
            SegmentedControl {
                width: parent.width
                fillWidth: true
                options: [
                    { value: "system", label: "跟随系统" },
                    { value: "light", label: "浅色" },
                    { value: "dark", label: "深色" }
                ]
                value: AppSettings.theme
                onPicked: value => AppSettings.theme = value
            }

            Field { text: "强调色" }
            Row {
                spacing: Theme.space4

                Repeater {
                    model: Theme.accents

                    delegate: Rectangle {
                        id: swatch

                        required property var modelData
                        readonly property color swatchColor: Theme.dark ? modelData.dark : modelData.light
                        readonly property bool selected: AppSettings.accent === modelData.key

                        width: Theme.accentTouchSize
                        height: width
                        radius: width / 2
                        color: "transparent"
                        border.width: selected ? 2 * Theme.lineWidth : 0
                        border.color: swatchColor

                        Rectangle {
                            anchors.centerIn: parent
                            width: Theme.accentTouchDot
                            height: width
                            radius: width / 2
                            color: swatch.swatchColor
                        }
                        MouseArea {
                            anchors.fill: parent
                            onClicked: AppSettings.accent = swatch.modelData.key
                        }
                    }
                }
                AppText {
                    anchors.verticalCenter: parent.verticalCenter
                    leftPadding: Theme.space6
                    text: Theme.accents.find(item => item.key === AppSettings.accent)?.name ?? ""
                    color: Theme.text3
                    font.pixelSize: Theme.fontSmall
                }
            }

            Divider {}

            Column {
                width: parent.width
                spacing: Theme.space6

                Item {
                    width: parent.width
                    height: Theme.lineBody

                    AppText {
                        height: parent.height
                        text: "数据占用"
                        color: Theme.text2
                    }
                    AppText {
                        anchors.right: parent.right
                        height: parent.height
                        text: root.library.formatSize(root.library.filesBytes + root.library.cacheBytes)
                        font.weight: Font.DemiBold
                    }
                }
                UsageBar {
                    width: parent.width
                    height: Theme.usageBarBigHeight
                    filesBytes: root.library.filesBytes
                    cacheBytes: root.library.cacheBytes
                }
            }

            UsageRow {
                dot: Theme.accent
                name: "文件库"
                description: `${root.library.totalFileCount} 个文件`
                amount: root.library.formatSize(root.library.filesBytes)
            }
            UsageRow {
                dot: Theme.text3
                name: "模型缓存"
                description: "清理后文件仍在，下次打开时重新解析"
                amount: root.library.formatSize(root.library.cacheBytes)
            }
            Item {
                width: parent.width
                height: Theme.space12 + clearButton.height

                ActionButton {
                    id: clearButton
                    x: Theme.settingsButtonIndent
                    anchors.bottom: parent.bottom
                    text: "清理缓存"
                    enabled: root.library.cacheBytes > 0
                    onClicked: root.library.clearModelCache()
                }
            }
            AppText {
                width: parent.width
                topPadding: Theme.space8
                visible: text.length > 0
                text: root.library.errorText
                color: Theme.danger
                wrapMode: Text.Wrap
                font.pixelSize: Theme.fontSmall
            }
            AppText {
                width: parent.width
                topPadding: Theme.space18
                text: "导入的文件和解析缓存存放在应用自己的存储里，卸载应用时会一并删除。"
                color: Theme.text3
                wrapMode: Text.Wrap
                lineHeight: Math.round(Theme.fontSmall * Theme.settingsHintLineHeight)
                lineHeightMode: Text.FixedHeight
                font.pixelSize: Theme.fontSmall
            }

            Divider {}

            Item {
                width: parent.width
                height: Theme.lineBody

                AppText {
                    height: parent.height
                    text: "上次解析"
                    color: Theme.text2
                }
                AppText {
                    anchors.right: parent.right
                    height: parent.height
                    text: root.parseStats.summary
                    color: root.parseStats.outcome === ParseStats.Running || root.parseStats.outcome === ParseStats.Failed
                           ? Theme.danger
                           : root.parseStats.outcome === ParseStats.Cancelled ? Theme.text2 : Theme.text
                    font.weight: Font.DemiBold
                    font.features: { "tnum": 1 } // 等宽数字
                }
            }
            AppText {
                width: parent.width
                topPadding: Theme.space8
                bottomPadding: Theme.space2
                visible: text.length > 0
                text: root.parseStats.note
                color: root.parseStats.outcome === ParseStats.NoRecord ? Theme.text3 : Theme.danger
                wrapMode: Text.Wrap
                lineHeight: Math.round(Theme.fontSmall * Theme.settingsHintLineHeight)
                lineHeightMode: Text.FixedHeight
                font.pixelSize: Theme.fontSmall
            }
            Repeater {
                model: root.parseStats.rows

                delegate: Item {
                    id: statRow

                    required property var modelData

                    width: column.width
                    height: (modelData.isStep ? Theme.space6 : Theme.space10) + valueText.height

                    AppText {
                        x: statRow.modelData.isStep ? Theme.space14 : 0
                        anchors.verticalCenter: valueText.verticalCenter
                        text: statRow.modelData.name
                        color: statRow.modelData.isStep ? Theme.text3 : Theme.text
                        font.pixelSize: valueText.font.pixelSize
                    }
                    AppText {
                        id: valueText
                        anchors { right: parent.right; bottom: parent.bottom }
                        height: statRow.modelData.isStep ? Theme.statStepLine : Theme.lineBody
                        text: statRow.modelData.value
                        color: Theme.text2
                        font.pixelSize: statRow.modelData.isStep ? Theme.fontSmall : Theme.fontBody
                        font.features: { "tnum": 1 } // 等宽数字
                    }
                }
            }
            Item {
                width: parent.width
                height: Theme.space14 + copyButton.height
                visible: root.parseStats.outcome !== ParseStats.NoRecord

                ActionButton {
                    id: copyButton
                    anchors.bottom: parent.bottom
                    text: copiedTimer.running ? "已复制" : "复制"
                    onClicked: {
                        root.parseStats.copyToClipboard()
                        copiedTimer.restart()
                    }

                    Timer {
                        id: copiedTimer
                        interval: Theme.copiedDuration
                    }
                }
            }
            AppText {
                width: parent.width
                topPadding: Theme.space14
                text: `STEP 查看器 ${Qt.application.version}`
                color: Theme.text3
                font.pixelSize: Theme.fontSmall
            }
        }
    }
}
