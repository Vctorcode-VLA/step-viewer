// 列表视图里的一个文件
pragma ComponentBehavior: Bound

import QtQuick
import StepViewer

Rectangle {
    id: root

    required property var model
    property bool last: false
    property var selectedIds: []
    property int renamingFileId: 0
    property bool searching: false
    signal picked(int fileId, int modifiers, bool forMenu) // forMenu：为了弹菜单
    signal opened(int fileId)
    signal menuRequested(int fileId, Item anchor)
    signal dragStarted(int fileId, url thumbnailUrl, DragHandler handler)
    signal renameCommitted(int fileId, string baseName)
    signal renameCancelled()

    readonly property int fileId: model.fileId
    readonly property bool isReady: model.state === "ready"
    readonly property bool selected: isReady && selectedIds.includes(fileId)
    readonly property bool renaming: isReady && fileId === renamingFileId
    readonly property bool hasThumbnail: String(model.thumbnailUrl).length > 0

    implicitHeight: Theme.rowHeight
    bottomLeftRadius: last ? Theme.radiusMenu : 0
    bottomRightRadius: last ? Theme.radiusMenu : 0
    color: selected ? Theme.accentRowSelected : hover.hovered && isReady ? Theme.surface2 : "transparent"

    HoverHandler { id: hover }

    FileDragHandler {
        id: dragHandler
        enabled: root.isReady && !root.renaming // 改名时左键拖动是选文字
        onActiveChanged: {
            if (active)
                root.dragStarted(root.fileId, root.model.thumbnailUrl, dragHandler)
        }
    }

    Rectangle {
        width: parent.width
        height: Theme.lineWidth
        color: Theme.border
    }

    MouseArea {
        anchors.fill: parent
        enabled: root.isReady && !root.renaming
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: mouse => {
            const forMenu = mouse.button === Qt.RightButton
            root.picked(root.fileId, mouse.modifiers, forMenu)
            if (forMenu)
                root.menuRequested(root.fileId, null)
        }
        onDoubleClicked: mouse => {
            if (mouse.button !== Qt.LeftButton)
                return
            // 按着 Ctrl 或 Shift 连点时，第二下不会再发 clicked，在这里补上
            if (mouse.modifiers & (Qt.ControlModifier | Qt.ShiftModifier))
                root.picked(root.fileId, mouse.modifiers, false)
            else
                root.opened(root.fileId)
        }
    }

    Rectangle {
        id: thumb
        anchors { left: parent.left; leftMargin: Theme.space10; verticalCenter: parent.verticalCenter }
        width: Theme.rowThumbWidth
        height: Theme.rowThumbHeight
        radius: Theme.radiusItem
        color: Theme.surface2

        Image {
            anchors.centerIn: parent
            width: Theme.rowImageWidth
            height: Theme.rowImageHeight
            visible: root.hasThumbnail
            source: root.model.thumbnailUrl
            fillMode: Image.PreserveAspectFit
            asynchronous: true
            mipmap: true
        }
        AppIcon {
            anchors.centerIn: parent
            visible: !root.hasThumbnail
            name: "cube"
            color: Theme.text3
        }
    }

    Item {
        id: nameCell
        anchors {
            left: parent.left
            leftMargin: Theme.space10 + Theme.rowThumbColumn
            right: sizeCell.left
            rightMargin: Theme.space12
            top: parent.top
            bottom: parent.bottom
        }

        FileNameLabel {
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width
            visible: !root.renaming
            baseName: root.model.baseName
            extension: root.model.extension
            note: root.searching ? root.model.folderPath : ""
            color: root.isReady ? Theme.text : Theme.text2
            weight: Font.DemiBold
        }

        Loader {
            anchors.verticalCenter: parent.verticalCenter
            x: -Theme.space8 - Theme.lineWidth
            width: parent.width
            active: root.renaming
            sourceComponent: RenameField {
                initialText: root.model.baseName
                onCommitted: text => root.renameCommitted(root.fileId, text)
                onCancelled: root.renameCancelled()
            }
        }
    }

    AppText {
        id: sizeCell
        anchors { right: dateCell.left; verticalCenter: parent.verticalCenter }
        width: Theme.rowSizeColumn
        text: root.model.sizeText
        color: Theme.text2
    }
    AppText {
        id: dateCell
        anchors {
            right: parent.right
            rightMargin: Theme.space8 + Theme.rowMoreColumn
            verticalCenter: parent.verticalCenter
        }
        width: Theme.rowDateColumn
        text: root.model.state === "importing" ? `正在导入 ${Math.round(root.model.progress * 100)}%`
              : root.model.state === "waiting" ? "等待导入" : root.model.dateTimeText
        color: Theme.text2
    }

    IconButton {
        id: more
        anchors { right: parent.right; rightMargin: Theme.space8 + Theme.space8; verticalCenter: parent.verticalCenter }
        visible: root.isReady
        iconName: "more"
        iconColor: Theme.text3
        onClicked: {
            root.picked(root.fileId, Qt.NoModifier, true)
            root.menuRequested(root.fileId, more)
        }
    }
}
