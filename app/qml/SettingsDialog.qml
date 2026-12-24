// 设置：主题、强调色、数据目录、数据占用和清理缓存，底部是版本号
pragma ComponentBehavior: Bound

import QtQuick
import StepViewer

AppDialog {
    id: dialog

    required property FileLibrary library

    function show() {
        library.refreshUsage()
        open()
    }

    title: "设置"
    closable: true
    width: Theme.settingsWidth

    component Field: Item {
        id: field

        property string label
        default property alias fieldData: fieldRow.data

        width: parent.width
        height: Theme.space16 + Theme.controlHeight

        AppText {
            anchors { left: parent.left; verticalCenter: fieldRow.verticalCenter }
            width: Theme.settingsLabelWidth
            text: field.label
            color: Theme.text2
        }
        Row {
            id: fieldRow
            anchors { left: parent.left; leftMargin: Theme.settingsLabelWidth + Theme.space10; bottom: parent.bottom }
            height: Theme.controlHeight
            spacing: Theme.space10
        }
    }

    component Hint: AppText {
        width: parent.width
        leftPadding: Theme.settingsLabelWidth + Theme.space10
        topPadding: Theme.space6
        wrapMode: Text.Wrap
        color: Theme.text3
        font.pixelSize: Theme.fontSmall
    }

    component UsageRow: Item {
        id: usageRow

        property color dot
        property string name
        property string description
        property string amount
        default property alias rowData: extra.data

        width: parent.width
        height: Theme.space14 + texts.height

        Rectangle {
            anchors { left: parent.left; verticalCenter: texts.verticalCenter }
            width: Theme.radiusMenu
            height: width
            radius: width / 2
            color: usageRow.dot
        }
        Column {
            id: texts
            anchors {
                left: parent.left
                leftMargin: Theme.radiusMenu + Theme.space10
                right: amountText.left
                rightMargin: Theme.space10
                bottom: parent.bottom
            }

            AppText {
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
            anchors {
                right: extra.left
                rightMargin: extra.width > 0 ? Theme.space10 : 0
                verticalCenter: texts.verticalCenter
            }
            text: usageRow.amount
            color: Theme.text2
        }
        Row {
            id: extra
            anchors { right: parent.right; verticalCenter: texts.verticalCenter }
        }
    }

    Field {
        label: "主题"

        SegmentedControl {
            options: [
                { value: "system", label: "跟随系统" },
                { value: "light", label: "浅色" },
                { value: "dark", label: "深色" }
            ]
            value: AppSettings.theme
            onPicked: value => AppSettings.theme = value
        }
    }

    Field {
        label: "强调色"

        Repeater {
            model: Theme.accents

            delegate: Rectangle {
                id: swatch

                required property var modelData
                readonly property color swatchColor: Theme.dark ? modelData.dark : modelData.light
                readonly property bool selected: AppSettings.accent === modelData.key

                anchors.verticalCenter: parent.verticalCenter
                width: Theme.accentDotRing
                height: width
                radius: width / 2
                color: "transparent"
                border.width: selected || activeFocus ? 2 * Theme.lineWidth : 0
                border.color: swatchColor
                activeFocusOnTab: true
                Keys.onSpacePressed: AppSettings.accent = modelData.key

                Rectangle {
                    anchors.centerIn: parent
                    width: Theme.accentDot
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
            text: Theme.accents.find(item => item.key === AppSettings.accent)?.name ?? ""
            color: Theme.text3
            font.pixelSize: Theme.fontSmall
        }
    }

    Field {
        label: "数据目录"

        Rectangle {
            width: dialog.availableWidth - Theme.settingsLabelWidth - changeButton.width - restoreButton.width
                   - 3 * Theme.space10
            height: Theme.controlHeight
            radius: Theme.radiusControl
            color: Theme.surface2
            border.width: Theme.lineWidth
            border.color: Theme.border

            AppText {
                anchors { fill: parent; leftMargin: Theme.space10; rightMargin: Theme.space10 }
                text: Theme.nativePath(AppSettings.dataDirectory)
                elide: Text.ElideMiddle
                font.family: Theme.monoFont
                font.pixelSize: Theme.fontSmall
            }
        }
        ActionButton {
            id: changeButton
            text: "更改…"
            onClicked: picker.change()
        }
        ActionButton {
            id: restoreButton
            text: "恢复默认"
            onClicked: picker.restore()
        }
    }
    Hint { text: "导入的文件和解析缓存都存放在这里。" }
    Hint {
        visible: AppSettings.nextDataDirectory !== AppSettings.dataDirectory
        color: Theme.text
        text: `重启应用后改用：${Theme.nativePath(AppSettings.nextDataDirectory) || "默认位置"}`
    }

    Item {
        width: parent.width
        height: Theme.space18 + Theme.space16 + Theme.lineWidth

        Rectangle {
            y: Theme.space18
            width: parent.width
            height: Theme.lineWidth
            color: Theme.border
        }
    }

    Column {
        width: parent.width
        spacing: Theme.space6

        Item {
            width: parent.width
            height: Theme.lineBody

            AppText {
                text: "数据占用"
                color: Theme.text2
            }
            AppText {
                anchors.right: parent.right
                text: dialog.library.formatSize(dialog.library.filesBytes + dialog.library.cacheBytes)
                font.weight: Font.DemiBold
            }
        }
        UsageBar {
            width: parent.width
            height: Theme.usageBarBigHeight
            filesBytes: dialog.library.filesBytes
            cacheBytes: dialog.library.cacheBytes
        }
    }

    UsageRow {
        dot: Theme.accent
        name: "文件库"
        description: `${dialog.library.totalFileCount} 个文件`
        amount: dialog.library.formatSize(dialog.library.filesBytes)
    }
    UsageRow {
        dot: Theme.text3
        name: "模型缓存"
        description: "清理后文件仍在，下次打开时重新解析"
        amount: dialog.library.formatSize(dialog.library.cacheBytes)

        ActionButton {
            text: "清理缓存"
            enabled: dialog.library.cacheBytes > 0
            onClicked: dialog.library.clearModelCache()
        }
    }
    AppText {
        width: parent.width
        topPadding: Theme.space8
        visible: text.length > 0
        text: dialog.library.errorText
        color: Theme.danger
        wrapMode: Text.Wrap
        font.pixelSize: Theme.fontSmall
    }
    AppText {
        width: parent.width
        topPadding: Theme.space14
        text: `STEP 查看器 ${Qt.application.version}`
        color: Theme.text3
        font.pixelSize: Theme.fontSmall
    }

    DataDirectoryPicker { id: picker }
}
