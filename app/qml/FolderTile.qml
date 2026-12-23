// 内容区里的子文件夹卡片
import QtQuick
import StepViewer

Rectangle {
    id: root

    property string name
    property int fileCount: 0
    signal clicked()
    signal contextRequested()

    implicitWidth: Theme.folderTileWidth
    implicitHeight: Theme.folderTileHeight
    radius: Theme.radiusCard
    color: hover.hovered ? Theme.surface2 : "transparent"
    border.width: Theme.lineWidth
    border.color: hover.hovered ? Theme.borderStrong : Theme.border

    HoverHandler { id: hover }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: mouse => {
            if (mouse.button === Qt.RightButton)
                root.contextRequested()
            else
                root.clicked()
        }
    }

    AppIcon {
        id: folderIcon
        anchors { left: parent.left; leftMargin: Theme.space14 + Theme.lineWidth; verticalCenter: parent.verticalCenter }
        name: "folder"
        size: Theme.iconBig
        color: Theme.accent
    }

    Column {
        anchors {
            left: folderIcon.right
            leftMargin: Theme.space12
            right: parent.right
            rightMargin: Theme.space14
            verticalCenter: parent.verticalCenter
        }

        AppText {
            width: parent.width
            text: root.name
            elide: Text.ElideRight
            font.weight: Font.DemiBold
        }
        AppText {
            text: `${root.fileCount} 个文件`
            color: Theme.text3
            font.pixelSize: Theme.fontSmall
        }
    }
}
