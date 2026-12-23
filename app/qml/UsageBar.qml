// 数据占用的两段条：文件和模型缓存
import QtQuick
import StepViewer

Item {
    id: root

    property real filesBytes: 0
    property real cacheBytes: 0
    readonly property real total: filesBytes + cacheBytes

    implicitHeight: Theme.usageBarHeight

    Rectangle {
        anchors.fill: parent
        visible: root.total <= 0
        radius: height / 2
        color: Theme.surface3
    }
    Row {
        anchors.fill: parent
        visible: root.total > 0
        spacing: Theme.space2

        Rectangle {
            id: filesSegment
            visible: root.filesBytes > 0
            width: (root.width - (root.cacheBytes > 0 ? Theme.space2 : 0)) * root.filesBytes / Math.max(1, root.total)
            height: root.height
            radius: height / 2
            color: Theme.accent
        }
        Rectangle {
            visible: root.cacheBytes > 0
            width: root.width - (filesSegment.visible ? filesSegment.width + Theme.space2 : 0)
            height: root.height
            radius: height / 2
            color: Theme.text3
        }
    }
}
