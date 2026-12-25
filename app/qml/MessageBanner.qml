// 错误条和提示条。message 为空时不显示
import QtQuick
import StepViewer

Rectangle {
    id: root

    property string message
    property bool isError: true
    property string iconName: isError ? "warn" : "check"
    property bool dismissable: true
    signal dismissed()

    visible: message.length > 0
    implicitHeight: Math.max(closeButton.height, label.implicitHeight) + 2 * (Theme.space8 + Theme.lineWidth)
    radius: Theme.radiusCard
    color: isError ? Theme.dangerSoft : Theme.surface
    border.width: Theme.lineWidth
    border.color: isError ? Theme.dangerBorder : Theme.borderStrong

    AppIcon {
        id: bannerIcon
        anchors { left: parent.left; leftMargin: Theme.space14 + Theme.lineWidth; verticalCenter: parent.verticalCenter }
        name: root.iconName
        color: root.isError ? Theme.danger : Theme.accent
    }
    AppText {
        id: label
        anchors {
            left: bannerIcon.right
            leftMargin: Theme.space10
            right: root.dismissable ? closeButton.left : parent.right
            rightMargin: Theme.space10
            verticalCenter: parent.verticalCenter
        }
        text: root.message
        wrapMode: Text.Wrap
    }
    ActionButton {
        id: closeButton
        anchors { right: parent.right; rightMargin: Theme.space8 + Theme.lineWidth; verticalCenter: parent.verticalCenter }
        visible: root.dismissable
        kind: "ghost"
        text: "关闭"
        onClicked: root.dismissed()
    }
}
