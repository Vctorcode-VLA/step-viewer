// 只有图标的方形按钮
import QtQuick
import QtQuick.Controls.Basic
import StepViewer

Button {
    id: control

    property string iconName
    property color iconColor: Theme.iconButtonColor
    property color baseColor: "transparent"
    property int size: Theme.iconButtonSize
    property int iconSize: Theme.iconButtonIconSize
    property int backgroundInset: Theme.iconButtonInset // 底色比按钮（可点范围）每边小多少
    property bool engaged: false // 开关打开时保持按下的样子
    property string tip // 名称：电脑上悬停时显示，手机上长按时显示；空字符串时没有

    implicitWidth: size
    implicitHeight: size
    padding: 0
    topInset: backgroundInset
    bottomInset: backgroundInset
    leftInset: backgroundInset
    rightInset: backgroundInset
    focusPolicy: Qt.TabFocus
    Keys.onReturnPressed: clicked()
    Keys.onEnterPressed: clicked()

    // 连接之后，长按再松开不触发按钮。电脑上不连接，按多久松开都算单击
    Component.onCompleted: {
        if (Theme.phone && tip.length > 0)
            pressAndHold.connect(toolTip.showHeld)
    }

    contentItem: Item {
        AppIcon {
            anchors.centerIn: parent
            name: control.iconName
            size: control.iconSize
            color: !control.enabled ? Theme.iconButtonDisabledColor : control.engaged ? Theme.text : control.iconColor
        }
    }

    background: Rectangle {
        radius: Theme.iconButtonRadius
        color: control.down || control.engaged ? Theme.surface3
               : Theme.hoverEffects && control.hovered ? Theme.surface2 : control.baseColor
        border.width: control.visualFocus ? Theme.lineWidth : 0
        border.color: Theme.accent
    }

    ControlTip {
        id: toolTip
        target: control
        text: control.tip
        hovered: control.hovered
        pressed: control.pressed
    }
}
