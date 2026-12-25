// 手机列表里的一个文件，顶上带分隔线。点一下打开，长按或点 ⋯ 出菜单
pragma ComponentBehavior: Bound

import QtQuick
import StepViewer

Item {
    id: root

    required property var model
    property bool searching: false
    signal openRequested(int fileId)
    signal menuRequested(int fileId, Item anchor) // anchor 是这一行的 ⋯ 按钮

    readonly property int fileId: model.fileId
    readonly property bool isReady: model.state === "ready"
    readonly property bool hasThumbnail: String(model.thumbnailUrl).length > 0

    implicitHeight: Theme.phoneRowHeight

    Rectangle {
        width: parent.width
        height: Theme.lineWidth
        color: Theme.border
    }

    MouseArea {
        anchors.fill: parent
        enabled: root.isReady
        onClicked: root.openRequested(root.fileId)
        onPressAndHold: root.menuRequested(root.fileId, more)
    }

    Rectangle {
        id: thumb
        anchors { left: parent.left; leftMargin: Theme.space16; verticalCenter: parent.verticalCenter }
        width: Theme.phoneRowThumbWidth
        height: Theme.phoneRowThumbHeight
        radius: Theme.radiusItem
        color: Theme.surface2

        Image {
            anchors.centerIn: parent
            width: Theme.phoneRowImageWidth
            height: Theme.phoneRowImageHeight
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

    Column {
        anchors {
            left: thumb.right
            leftMargin: Theme.space12
            right: more.left
            rightMargin: Theme.space12
            verticalCenter: parent.verticalCenter
        }
        spacing: Theme.lineWidth

        FileNameLabel {
            width: parent.width
            baseName: root.model.baseName
            extension: root.model.extension
            color: root.isReady ? Theme.text : Theme.text2
            weight: Font.DemiBold
        }
        AppText {
            width: parent.width
            height: Theme.lineSmall
            elide: Text.ElideRight
            color: Theme.text3
            font.pixelSize: Theme.fontCaption
            text: {
                const parts = [root.model.sizeText]
                if (root.model.state === "importing")
                    parts.push(`正在导入 ${Math.round(root.model.progress * 100)}%`)
                else if (root.model.state === "waiting")
                    parts.push("等待导入")
                else
                    parts.push(root.model.dateTimeText)
                if (root.searching && root.model.folderPath)
                    parts.push(root.model.folderPath)
                return parts.join(" · ")
            }
        }
    }

    // 导入中没有 ⋯，位置照留
    IconButton {
        id: more
        anchors { right: parent.right; rightMargin: Theme.space4; verticalCenter: parent.verticalCenter }
        opacity: root.isReady ? 1 : 0
        enabled: root.isReady
        iconColor: Theme.text3
        iconName: "more"
        tip: "更多"
        onClicked: root.menuRequested(root.fileId, more)
    }
}
