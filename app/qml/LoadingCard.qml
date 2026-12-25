// 读入进度：文件名、步骤、进度条和取消
import QtQuick
import StepViewer

Rectangle {
    id: root

    required property StepDocument document
    signal cancelRequested()

    implicitWidth: Theme.loadingWidth
    implicitHeight: texts.height + 2 * (Theme.space14 + Theme.lineWidth)
    radius: Theme.radiusCard
    color: Theme.surface
    border.width: Theme.lineWidth
    border.color: Theme.border

    DropShadow {}

    Column {
        id: texts
        anchors {
            left: parent.left
            leftMargin: Theme.space16 + Theme.lineWidth
            right: cancelButton.left
            rightMargin: Theme.space16
            verticalCenter: parent.verticalCenter
        }
        spacing: Theme.radiusItem

        AppText {
            width: parent.width
            text: root.document.loadingFileName
            elide: Text.ElideMiddle
            font.weight: Font.DemiBold
        }
        AppText {
            width: parent.width
            text: `${root.document.loadingStep}…`
            color: Theme.text2
            font.pixelSize: Theme.fontSmall
        }
        ThinProgressBar {
            width: parent.width
            value: root.document.loadingProgress
        }
    }

    ActionButton {
        id: cancelButton
        anchors { right: parent.right; rightMargin: Theme.space16 + Theme.lineWidth; verticalCenter: parent.verticalCenter }
        implicitHeight: Theme.controlHeight
        text: root.document.cancelling ? "正在取消" : "取消"
        enabled: !root.document.cancelling
        onClicked: root.cancelRequested()
    }
}
