// 只有图标的方形按钮
import QtQuick
import QtQuick.Controls.Basic
import StepViewer

Button {
    id: control

    property string iconName
    property color iconColor: Theme.text2
    property color baseColor: "transparent"
    property int size: Theme.controlHeight
    property int iconSize: Theme.iconSize
    property bool engaged: false // 开关打开时保持按下的样子
    property string tip // 悬停提示，空字符串时没有

    implicitWidth: size
    implicitHeight: size
    padding: 0
    focusPolicy: Qt.TabFocus
    Keys.onReturnPressed: clicked()
    Keys.onEnterPressed: clicked()

    contentItem: Item {
        AppIcon {
            anchors.centerIn: parent
            name: control.iconName
            size: control.iconSize
            color: !control.enabled ? Theme.text3 : control.engaged ? Theme.text : control.iconColor
        }
    }

    background: Rectangle {
        radius: Theme.radiusControl
        color: control.down || control.engaged ? Theme.surface3 : control.hovered ? Theme.surface2 : control.baseColor
        border.width: control.visualFocus ? Theme.lineWidth : 0
        border.color: Theme.accent
    }

    ToolTip {
        id: toolTip
        popupType: Popup.Item
        visible: control.tip.length > 0 && control.hovered
        delay: Theme.tooltipDelay
        text: control.tip
        x: (control.width - width) / 2
        y: control.height + Theme.space6
        margins: Theme.space4
        padding: Theme.space6

        contentItem: AppText {
            text: toolTip.text
            font.pixelSize: Theme.fontSmall
        }
        background: Rectangle {
            radius: Theme.radiusControl
            color: Theme.surface
            border.width: Theme.lineWidth
            border.color: Theme.border
        }
    }
}
