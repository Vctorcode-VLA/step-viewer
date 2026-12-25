// 孤立时浮在视图顶部的提示条
import QtQuick
import StepViewer

Rectangle {
    id: root

    property string label
    property real maximumWidth: Infinity // 名称太长时省略，整条不超过这个宽度
    // 除名称以外各部分的宽度
    readonly property real frameWidth: Theme.space12 + Theme.isolateBarEndPadding + 2 * Theme.lineWidth
                                       + isolateIcon.width + prefix.width + exitButton.width + 2 * row.spacing
    signal exitRequested()

    implicitWidth: row.width + Theme.space12 + Theme.isolateBarEndPadding + 2 * Theme.lineWidth
    implicitHeight: exitButton.height + 2 * (Theme.isolateBarPadding + Theme.lineWidth)
    radius: Theme.radiusCard
    color: Theme.surface
    border.width: Theme.lineWidth
    border.color: Theme.accent

    DropShadow {}

    Row {
        id: row
        x: Theme.space12 + Theme.lineWidth
        anchors.verticalCenter: parent.verticalCenter
        spacing: Theme.space10

        AppIcon {
            id: isolateIcon
            anchors.verticalCenter: parent.verticalCenter
            name: "isolate"
            color: Theme.accent
        }
        Row {
            anchors.verticalCenter: parent.verticalCenter

            AppText {
                id: prefix
                text: "孤立："
                font.pixelSize: Theme.fontIsolateLabel
            }
            AppText {
                width: Math.min(implicitWidth, Theme.isolateLabelMaxWidth,
                                Math.max(0, root.maximumWidth - root.frameWidth))
                text: root.label
                elide: Text.ElideRight
                maximumLineCount: 1
                font.pixelSize: Theme.fontIsolateLabel
                font.weight: Font.DemiBold
            }
        }
        ActionButton {
            id: exitButton
            implicitHeight: Theme.smallButtonHeight
            leftPadding: Theme.smallButtonPadding
            rightPadding: Theme.smallButtonPadding
            fontSize: Theme.fontSmall
            kind: "primary"
            text: "退出孤立"
            onClicked: root.exitRequested()
        }
    }
}
