// 测量结果里的分隔线，上下带留白
import QtQuick
import StepViewer

Item {
    implicitHeight: Theme.lineWidth + 2 * Theme.space8

    Rectangle {
        anchors.verticalCenter: parent.verticalCenter
        width: parent.width
        height: Theme.lineWidth
        color: Theme.border
    }
}
