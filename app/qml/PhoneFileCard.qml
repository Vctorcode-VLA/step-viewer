// 手机网格里的一个文件。点一下打开，长按或点 ⋯ 出菜单
pragma ComponentBehavior: Bound

import QtQuick
import StepViewer

Item {
    id: root

    required property var model
    property bool searching: false
    signal openRequested(int fileId)
    signal menuRequested(int fileId, Item anchor) // anchor 是这张卡片的 ⋯ 按钮

    readonly property int fileId: model.fileId
    readonly property bool isReady: model.state === "ready"
    readonly property bool hasThumbnail: String(model.thumbnailUrl).length > 0
    readonly property int percent: Math.round(model.progress * 100)

    implicitHeight: Math.round((width - 2 * Theme.lineWidth) * Theme.thumbAspect) + Theme.phoneCardMetaHeight
                    + 2 * Theme.lineWidth

    Rectangle {
        anchors.fill: parent
        radius: Theme.radiusCard
        color: Theme.surface
        border.width: Theme.lineWidth
        border.color: Theme.border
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
                width: Theme.phoneCardProgressWidth
                visible: root.model.state === "importing"
                value: root.model.progress
            }
            AppText {
                anchors.horizontalCenter: parent.horizontalCenter
                text: root.model.state === "importing" ? `正在导入 ${root.percent}%`
                      : root.model.state === "waiting" ? "等待导入" : "打开后生成缩略图"
                color: Theme.text3
                font.pixelSize: Theme.fontCaption
            }
        }
    }

    FileNameLabel {
        id: nameLabel
        x: Theme.lineWidth + Theme.space12
        y: thumb.y + thumb.height + Theme.phoneCardMetaTop
        width: parent.width - 2 * x
        baseName: root.model.baseName
        extension: root.model.extension
        color: root.isReady ? Theme.text : Theme.text2
        weight: Font.DemiBold
    }
    AppText {
        x: nameLabel.x
        y: nameLabel.y + nameLabel.height + Theme.lineWidth
        width: nameLabel.width
        height: Theme.lineSmall
        elide: Text.ElideRight
        color: Theme.text3
        font.pixelSize: Theme.fontCaption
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

    MouseArea {
        anchors.fill: parent
        enabled: root.isReady
        onClicked: root.openRequested(root.fileId)
        onPressAndHold: root.menuRequested(root.fileId, more)
    }

    IconButton {
        id: more
        anchors { right: parent.right; top: parent.top }
        visible: root.isReady
        backgroundInset: Theme.cardMoreInset
        iconSize: Theme.cardMoreIconSize
        baseColor: Theme.surface
        iconName: "more"
        tip: "更多"
        onClicked: root.menuRequested(root.fileId, more)

        // 阴影跟着画出来的底色，不跟着可点范围
        Item {
            anchors.fill: parent
            anchors.margins: more.backgroundInset
            z: -2

            DropShadow {
                small: true
                radius: Theme.iconButtonRadius
            }
        }
    }
}
