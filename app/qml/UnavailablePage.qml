// 数据目录或数据库打不开时的整页说明。手机上没有数据目录可改，只有原因和“退出”
import QtQuick
import StepViewer

Item {
    id: page

    required property FileLibrary library

    Rectangle {
        anchors.centerIn: parent
        width: Math.min(parent.width - 2 * Theme.space20, Theme.unavailableWidth)
        height: column.height + 2 * Theme.space20
        radius: Theme.radiusCard
        color: Theme.surface
        border.width: Theme.lineWidth
        border.color: Theme.border

        Column {
            id: column
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: Theme.space20 }
            spacing: Theme.space10

            AppIcon {
                anchors.horizontalCenter: parent.horizontalCenter
                name: "warn"
                size: Theme.iconHuge
                color: Theme.danger
            }
            AppText {
                anchors.horizontalCenter: parent.horizontalCenter
                text: "文件库打不开"
                font.pixelSize: Theme.fontTitle
                font.weight: Font.DemiBold
            }
            AppText {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                text: page.library.unavailableReason
                color: Theme.text2
            }
            AppText {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WrapAnywhere
                visible: !Theme.phone
                text: `数据目录：${Theme.nativePath(AppSettings.dataDirectory)}`
                color: Theme.text3
                font.pixelSize: Theme.fontSmall
            }
            AppText {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WrapAnywhere
                visible: !Theme.phone && AppSettings.nextDataDirectory !== AppSettings.dataDirectory
                text: `已记下，重启应用后改用：${Theme.nativePath(AppSettings.nextDataDirectory) || "默认位置"}`
            }
            Item {
                width: parent.width
                height: buttons.height + Theme.space8

                Row {
                    id: buttons
                    anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom }
                    spacing: Theme.space8

                    ActionButton {
                        visible: !Theme.phone
                        kind: "primary"
                        text: "更改数据目录"
                        onClicked: picker.change()
                    }
                    ActionButton {
                        visible: !Theme.phone
                        text: "恢复默认位置"
                        onClicked: picker.restore()
                    }
                    ActionButton {
                        text: "退出"
                        onClicked: Qt.quit()
                    }
                }
            }
        }
    }

    DataDirectoryPicker { id: picker }
}
