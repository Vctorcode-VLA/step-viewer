// 细滚动条，只在内容超出时出现
import QtQuick
import QtQuick.Controls.Basic
import StepViewer

ScrollBar {
    id: control

    padding: Theme.scrollBarMargin
    policy: size < 1.0 ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff

    contentItem: Rectangle {
        implicitWidth: Theme.scrollBarWidth
        implicitHeight: Theme.scrollBarWidth
        radius: width / 2
        color: control.pressed || control.hovered ? Theme.text3 : Theme.borderStrong
    }
}
