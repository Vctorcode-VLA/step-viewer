// 拖动文件库的文件或装配体的零件时跟着光标的示意块：被拖的那个的缩略图和名称，多个时叠几层并标出个数。
// 窗口内拖放按 Drag.hotSpot 的位置找放置区，所以它必须真的跟着光标移动。
// 放置区从 drop.source 取 items、unit 和 addToZone，不必知道拖的是什么
import QtQuick
import StepViewer

Item {
    id: ghost

    required property string dragKey // 放置区按它的 keys 认
    required property string unit    // 接在个数后面，例如“个文件”
    required property var addToZone  // 函数 (zoneId, items)，把 items 放进这个加工区
    property var items: []
    property string itemName
    property url thumbnailUrl
    // 正在拖的那张卡片或那一行的 DragHandler；它中途被销毁时自动变成 null，拖动随之取消
    property DragHandler handler: null

    function start(newHandler, newItems, newItemName, newThumbnailUrl) {
        items = newItems
        itemName = newItemName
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
    Drag.keys: [dragKey]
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
        visible: ghost.items.length > 2
    }
    Card {
        x: Theme.dragGhostLayerOffset
        y: Theme.dragGhostLayerOffset
        visible: ghost.items.length > 1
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
            text: ghost.itemName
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
        visible: ghost.items.length > 1
        color: Theme.accent

        AppText {
            id: count
            anchors.centerIn: parent
            text: ghost.items.length
            color: Theme.accentText
            font.pixelSize: Theme.fontTiny
            font.weight: Font.DemiBold
        }
    }
}
