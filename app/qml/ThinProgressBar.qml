// 进度条。value 为负数时是不确定状态，有一段来回移动
import QtQuick
import StepViewer

Rectangle {
    id: root

    property real value: 0
    readonly property bool indeterminate: value < 0

    implicitHeight: Theme.progressHeight
    radius: height / 2
    color: Theme.surface3
    clip: true

    Rectangle {
        visible: !root.indeterminate
        width: root.width * Math.min(1, Math.max(0, root.value))
        height: parent.height
        radius: parent.radius
        color: Theme.accent
    }

    Rectangle {
        id: runner
        visible: root.indeterminate
        width: root.width / 4
        height: parent.height
        radius: parent.radius
        color: Theme.accent

        // 隐藏时不播放动画
        NumberAnimation on x {
            running: root.indeterminate && root.visible
            loops: Animation.Infinite
            from: -runner.width
            to: root.width
            duration: 1200
        }
    }
}
