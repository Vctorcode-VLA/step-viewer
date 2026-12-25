// 没有内容时的说明
import QtQuick
import StepViewer

Rectangle {
    id: root

    property string iconName: "cube"
    property string title
    property string description
    property bool canImport: false
    signal importRequested()

    implicitHeight: Theme.emptyHeight
    radius: Theme.radiusCard
    color: Theme.surface
    border.width: Theme.lineWidth
    border.color: Theme.border

    Column {
        anchors.centerIn: parent
        width: parent.width - 2 * Theme.space20
        spacing: Theme.space6

        AppIcon {
            anchors.horizontalCenter: parent.horizontalCenter
            name: root.iconName
            size: Theme.iconHuge
            color: Theme.text3
        }
        AppText {
            anchors.horizontalCenter: parent.horizontalCenter
            topPadding: Theme.space6
            text: root.title
            font.pixelSize: Theme.fontTitle
            font.weight: Font.DemiBold
        }
        AppText {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            text: root.description
            color: Theme.text3
            font.pixelSize: Theme.fontEmptyText
        }
        Item {
            anchors.horizontalCenter: parent.horizontalCenter
            visible: root.canImport
            width: importButton.width
            height: importButton.height + Theme.emptyButtonGap - parent.spacing

            ActionButton {
                id: importButton
                anchors.bottom: parent.bottom
                kind: "primary"
                iconName: "import"
                text: "导入"
                onClicked: root.importRequested()
            }
        }
    }
}
