// 手机视图上的提示条：“已隐藏 N 个 · 显示全部”
import QtQuick
import StepViewer

Rectangle {
    id: root

    required property int count
    signal showAllRequested()

    implicitWidth: row.width + Theme.space12 + Theme.space4 + 2 * Theme.lineWidth
    implicitHeight: Theme.hiddenBarHeight
    radius: Theme.radiusCard
    color: Theme.surface
    border.width: Theme.lineWidth
    border.color: Theme.border

    DropShadow {}

    MouseArea {
        anchors.fill: parent
        z: -1
    }

    Row {
        id: row
        x: Theme.space12 + Theme.lineWidth
        anchors.verticalCenter: parent.verticalCenter
        spacing: Theme.space8

        AppIcon {
            anchors.verticalCenter: parent.verticalCenter
            name: "eye-off"
        }
        AppText {
            anchors.verticalCenter: parent.verticalCenter
            text: `已隐藏 ${root.count} 个`
            color: Theme.text2
            font.pixelSize: Theme.fontSmall
        }
        ActionButton {
            anchors.verticalCenter: parent.verticalCenter
            implicitHeight: Theme.smallButtonHeight
            leftPadding: Theme.smallButtonPadding
            rightPadding: Theme.smallButtonPadding
            fontSize: Theme.fontSmall
            fontWeight: Font.DemiBold
            kind: "ghost"
            ghostColor: Theme.accent
            text: "显示全部"
            onClicked: root.showAllRequested()
        }
    }
}
