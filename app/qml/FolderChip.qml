// 手机文件库里的一个子文件夹：图标、名称、文件数。点一下进去，长按由使用者出菜单
import QtQuick
import QtQuick.Controls.Basic
import StepViewer

AbstractButton {
    id: control

    required property string name
    required property int fileCount
    property int maximumWidth: 0 // 名称太长时省略，整个不超过这么宽

    implicitWidth: implicitContentWidth + leftPadding + rightPadding
    implicitHeight: Theme.folderChipHeight
    padding: 0
    leftPadding: Theme.space12 + Theme.lineWidth
    rightPadding: Theme.space14 + Theme.lineWidth
    focusPolicy: Qt.TabFocus

    contentItem: Row {
        spacing: Theme.space8

        AppIcon {
            id: icon
            anchors.verticalCenter: parent.verticalCenter
            name: "folder"
            size: Theme.folderChipIconSize
            color: Theme.accent
        }
        AppText {
            anchors.verticalCenter: parent.verticalCenter
            width: Math.min(implicitWidth, control.maximumWidth - control.leftPadding - control.rightPadding
                                           - icon.width - count.implicitWidth - 2 * parent.spacing)
            text: control.name
            elide: Text.ElideRight
        }
        AppText {
            id: count
            anchors.verticalCenter: parent.verticalCenter
            text: control.fileCount
            color: Theme.text3
            font.pixelSize: Theme.fontSmall
        }
    }

    background: Rectangle {
        radius: Theme.radiusCard
        color: control.down ? Theme.surface2 : "transparent"
        border.width: Theme.lineWidth
        border.color: control.visualFocus ? Theme.accent : Theme.border
    }
}
