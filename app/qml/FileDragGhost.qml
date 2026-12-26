// 拖动文件时跟着光标的示意块：被拖的文件的缩略图和名称，多个文件时叠几层并标出个数。
// 窗口内拖放按 Drag.hotSpot 的位置找放置区，所以它必须真的跟着光标移动。
// 放置区的 keys 用 "step-viewer/library-files"，要放入的文件从 drop.source.fileIds 取
import QtQuick
import StepViewer

Item {
    id: ghost

    property var fileIds: []
    property string fileName
    property url thumbnailUrl
    // 正在拖的那张卡片或那一行的 DragHandler；它中途被销毁时自动变成 null，拖动随之取消
    property DragHandler handler: null

    function start(newHandler, newFileIds, newFileName, newThumbnailUrl) {
        fileIds = newFileIds
        fileName = newFileName
        thumbnailUrl = newThumbnailUrl
        moveTo(newHandler.centroid.scenePosition)
        handler = newHandler
    }

    function moveTo(scenePosition) {
        const position = parent.mapFromItem(null, scenePosition)
        x = position.x - Drag.hotSpot.x
        y = position.y - Drag.hotSpot.y
    }

    width: Theme.dragGhostWidth
    height: Theme.dragGhostHeight
    visible: handler !== null

    Drag.dragType: Drag.Internal
    Drag.keys: ["step-viewer/library-files"]
    Drag.hotSpot: Qt.point(-Theme.dragGhostOffset, -Theme.dragGhostOffset) // 在光标右下方，不被光标挡住
    onHandlerChanged: Drag.active = handler !== null

    Connections {
        target: ghost.handler
        function onCentroidChanged() {
            if (ghost.handler.active) // 松开后 centroid 会清零
                ghost.moveTo(ghost.handler.centroid.scenePosition)
        }
        function onActiveChanged() {
            if (ghost.handler.active)
                return
            ghost.Drag.drop() // 要在 Drag.active 变回 false 之前
            ghost.handler = null
        }
    }

    component Card: Rectangle {
        width: ghost.width
        height: ghost.height
        radius: Theme.radiusGroup
        color: Theme.surface
        border.width: Theme.lineWidth
        border.color: Theme.accent
    }

    // 后面露出的一两层边缘，离得远的先画
    Card {
        x: 2 * Theme.dragGhostLayerOffset
        y: 2 * Theme.dragGhostLayerOffset
        visible: ghost.fileIds.length > 2
    }
    Card {
        x: Theme.dragGhostLayerOffset
        y: Theme.dragGhostLayerOffset
        visible: ghost.fileIds.length > 1
    }
    Card {
        DropShadow { radius: Theme.radiusGroup }

        Item {
            id: thumb
            x: Theme.space10
            anchors.verticalCenter: parent.verticalCenter
            width: Theme.rowImageWidth
            height: Theme.rowImageHeight

            Image {
                id: image
                anchors.fill: parent
                source: ghost.thumbnailUrl
                fillMode: Image.PreserveAspectFit
                asynchronous: true
                mipmap: true
            }
            AppIcon {
                anchors.centerIn: parent
                visible: image.status !== Image.Ready
                name: "cube"
                color: Theme.text3
            }
        }
        AppText {
            anchors {
                left: thumb.right
                leftMargin: Theme.space8
                right: parent.right
                rightMargin: Theme.space10
                verticalCenter: parent.verticalCenter
            }
            text: ghost.fileName
            elide: Text.ElideRight
            font.pixelSize: Theme.fontSmall
            font.weight: Font.DemiBold
        }
    }

    Rectangle {
        anchors {
            right: parent.right
            top: parent.top
            rightMargin: -Theme.dragGhostBadgeOverhang
            topMargin: -Theme.dragGhostBadgeOverhang
        }
        width: Math.max(height, count.implicitWidth + 2 * Theme.space6)
        height: Theme.dragGhostBadgeSize
        radius: height / 2
        visible: ghost.fileIds.length > 1
        color: Theme.accent

        AppText {
            id: count
            anchors.centerIn: parent
            text: ghost.fileIds.length
            color: Theme.accentText
            font.pixelSize: Theme.fontTiny
            font.weight: Font.DemiBold
        }
    }
}
