// 手机查看页的工具按钮：药丸形底色里一个图标，下面一行小字。整格都能点
import QtQuick
import QtQuick.Controls.Basic
import StepViewer

AbstractButton {
    id: control

    property string iconName
    property bool engaged: false // 开着的工具用强调色
    property bool inTopBar: false // 横屏顶栏里的药丸小一些

    focusPolicy: Qt.TabFocus

    contentItem: Item {
        Column {
            anchors.centerIn: parent
            spacing: Theme.toolLabelGap

            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                width: control.inTopBar ? Theme.topBarPillWidth : Theme.toolPillWidth
                height: control.inTopBar ? Theme.topBarPillHeight : Theme.toolPillHeight
                radius: height / 2
                color: !control.enabled ? "transparent"
                       : control.engaged ? Theme.accentTreeSelected
                       : control.down ? Theme.surface3 : "transparent"

                AppIcon {
                    anchors.centerIn: parent
                    name: control.iconName
                    size: Theme.toolIconSize
                    color: !control.enabled ? Theme.borderStrong : control.engaged ? Theme.accent : Theme.text
                }
            }
            AppText {
                anchors.horizontalCenter: parent.horizontalCenter
                height: Theme.toolLabelLine
                text: control.text
                color: !control.enabled ? Theme.borderStrong : control.engaged ? Theme.accent : Theme.text2
                font.pixelSize: Theme.fontToolLabel
                font.weight: control.enabled && control.engaged ? Font.DemiBold : Font.Normal
            }
        }
    }
}
