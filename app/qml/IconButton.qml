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
            color: control.enabled ? control.iconColor : Theme.text3
        }
    }

    background: Rectangle {
        radius: Theme.radiusControl
        color: control.down ? Theme.surface3 : control.hovered ? Theme.surface2 : control.baseColor
        border.width: control.visualFocus ? Theme.lineWidth : 0
        border.color: Theme.accent
    }
}
