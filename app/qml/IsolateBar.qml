// 孤立时浮在视图顶部的提示条
import QtQuick
import StepViewer

Rectangle {
    id: root

    property string label
    signal exitRequested()

    implicitWidth: row.width + Theme.space12 + Theme.radiusItem + 2 * Theme.lineWidth
    implicitHeight: exitButton.height + 2 * (Theme.radiusItem + Theme.lineWidth)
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
            anchors.verticalCenter: parent.verticalCenter
            name: "isolate"
            color: Theme.accent
        }
        Row {
            anchors.verticalCenter: parent.verticalCenter

            AppText { text: "孤立：" }
            AppText {
                width: Math.min(implicitWidth, Theme.isolateLabelMaxWidth)
                text: root.label
                elide: Text.ElideRight
                maximumLineCount: 1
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
