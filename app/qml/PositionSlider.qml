// 滑块：在轨道上任何位置按下或拖动都把值设到那里。不接受键盘焦点
import QtQuick
import StepViewer

Item {
    id: root

    property real from
    property real to
    property real value
    signal moved(real value) // 按下和拖动时连续发出；value 由使用者写回

    // 滑块头的中心走 sliderWidth，两头各多出半个滑块头
    implicitWidth: Theme.sliderWidth + Theme.sliderThumbSize
    implicitHeight: Theme.compactControlHeight
    enabled: to > from

    Rectangle {
        anchors.verticalCenter: parent.verticalCenter
        width: parent.width
        height: Theme.progressHeight
        radius: height / 2
        color: Theme.surface3
    }

    Rectangle {
        anchors.verticalCenter: parent.verticalCenter
        x: root.to > root.from ? (root.width - width) * (root.value - root.from) / (root.to - root.from) : 0
        width: Theme.sliderThumbSize
        height: width
        radius: width / 2
        color: Theme.surface
        border.width: Theme.sliderThumbBorder
        border.color: Theme.accent

        DropShadow {
            small: true
            radius: parent.radius
        }
    }

    MouseArea {
        anchors.fill: parent
        preventStealing: true

        function pick(x) {
            const travel = width - Theme.sliderThumbSize
            const fraction = Math.min(1, Math.max(0, (x - Theme.sliderThumbSize / 2) / travel))
            root.moved(root.from + fraction * (root.to - root.from))
        }

        onPressed: mouse => pick(mouse.x)
        onPositionChanged: mouse => pick(mouse.x) // 没开 hoverEnabled，只在按着时发
    }
}
