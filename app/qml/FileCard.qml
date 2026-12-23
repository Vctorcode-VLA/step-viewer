// 网格视图里的一个文件
pragma ComponentBehavior: Bound

import QtQuick
import StepViewer

Item {
    id: root

    required property var model
    property int selectedFileId: 0
    property int renamingFileId: 0
    property bool searching: false
    signal picked(int fileId)
    signal opened(int fileId)
    signal menuRequested(int fileId, Item anchor) // anchor 为空时在光标处弹出
    signal renameCommitted(int fileId, string baseName)
    signal renameCancelled()

    readonly property int fileId: model.fileId
    readonly property bool isReady: model.state === "ready"
    readonly property bool selected: isReady && fileId === selectedFileId
    readonly property bool renaming: isReady && fileId === renamingFileId
    readonly property bool hasThumbnail: String(model.thumbnailUrl).length > 0
    readonly property int percent: Math.round(model.progress * 100)

    implicitHeight: Math.round((width - 2 * Theme.lineWidth) * Theme.thumbAspect) + Theme.cardMetaHeight
                    + 2 * Theme.lineWidth

    HoverHandler { id: hover }

    Rectangle {
        id: panel
        anchors.fill: parent
        radius: Theme.radiusCard
        color: Theme.surface
        border.width: Theme.lineWidth
        border.color: root.selected ? Theme.accent : hover.hovered ? Theme.borderStrong : Theme.border

        DropShadow {
            visible: hover.hovered && !root.selected
            small: true
        }
    }
    Rectangle {
        anchors.fill: parent
        anchors.margins: -Theme.lineWidth
        visible: root.selected
        radius: Theme.radiusCard + Theme.lineWidth
        color: "transparent"
        border.width: Theme.lineWidth
        border.color: Theme.accent
    }

    Rectangle {
        id: thumb
        x: Theme.lineWidth
        y: Theme.lineWidth
        width: parent.width - 2 * Theme.lineWidth
        height: Math.round(width * Theme.thumbAspect)
        topLeftRadius: Theme.radiusMenu
        topRightRadius: Theme.radiusMenu
        color: Theme.surface2

        Image {
            anchors.centerIn: parent
            width: parent.width * Theme.thumbImageWidth
            height: parent.height * Theme.thumbImageHeight
            visible: root.hasThumbnail
            source: root.model.thumbnailUrl
            fillMode: Image.PreserveAspectFit
            asynchronous: true
            mipmap: true
        }

        Column {
            anchors.centerIn: parent
            visible: !root.hasThumbnail
            spacing: Theme.space8

            AppIcon {
                anchors.horizontalCenter: parent.horizontalCenter
                name: "cube"
                size: Theme.iconBig
                color: Theme.text3
            }
            ThinProgressBar {
                anchors.horizontalCenter: parent.horizontalCenter
                width: Theme.cardProgressWidth
                visible: root.model.state === "importing"
                value: root.model.progress
            }
            AppText {
                anchors.horizontalCenter: parent.horizontalCenter
                text: root.model.state === "importing" ? `正在导入 ${root.percent}%`
                      : root.model.state === "waiting" ? "等待导入" : "打开后生成缩略图"
                color: Theme.text3
                font.pixelSize: Theme.fontSmall
            }
        }
    }

    Rectangle {
        id: meta
        x: Theme.lineWidth
        y: thumb.y + thumb.height
        width: thumb.width
        height: Theme.cardMetaHeight
        bottomLeftRadius: Theme.radiusMenu
        bottomRightRadius: Theme.radiusMenu
        color: root.selected ? Theme.accentCardSelected : "transparent"

        FileNameLabel {
            x: Theme.space12
            y: Theme.radiusMenu
            width: parent.width - 2 * Theme.space12
            visible: !root.renaming
            baseName: root.model.baseName
            extension: root.model.extension
            color: root.isReady ? Theme.text : Theme.text2
            weight: Font.DemiBold
        }

        AppText {
            x: Theme.space12
            y: root.renaming ? Theme.treeItemHeight + Theme.space2
                             : Theme.radiusMenu + Theme.lineBody + Theme.lineWidth
            width: parent.width - 2 * Theme.space12
            height: Theme.lineSmall
            elide: Text.ElideRight
            color: Theme.text3
            font.pixelSize: Theme.fontSmall
            text: {
                const parts = [root.model.sizeText]
                if (root.model.state === "importing")
                    parts.push("正在复制")
                else if (root.model.state === "ready")
                    parts.push(root.model.dateText)
                if (root.searching && root.model.folderPath)
                    parts.push(root.model.folderPath)
                return parts.join(" · ")
            }
        }
    }

    MouseArea {
        anchors.fill: parent
        enabled: root.isReady && !root.renaming
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: mouse => {
            root.picked(root.fileId)
            if (mouse.button === Qt.RightButton)
                root.menuRequested(root.fileId, null)
        }
        onDoubleClicked: mouse => {
            if (mouse.button === Qt.LeftButton)
                root.opened(root.fileId)
        }
    }

    Loader {
        x: meta.x + Theme.radiusItem
        y: meta.y + Theme.radiusItem
        width: meta.width - 2 * Theme.radiusItem
        active: root.renaming
        sourceComponent: RenameField {
            initialText: root.model.baseName
            onCommitted: text => root.renameCommitted(root.fileId, text)
            onCancelled: root.renameCancelled()
        }
    }

    IconButton {
        id: more
        anchors { right: parent.right; top: parent.top; margins: Theme.space6 + Theme.lineWidth }
        visible: root.isReady && hover.hovered
        iconName: "more"
        baseColor: Theme.surface
        onClicked: {
            root.picked(root.fileId)
            root.menuRequested(root.fileId, more)
        }

        DropShadow {
            small: true
            radius: Theme.radiusControl
        }
    }
}
