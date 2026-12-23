// 放在面板里面、画在面板下层的阴影。small 为 true 时只要贴边的一层
import QtQuick
import QtQuick.Effects
import StepViewer

Item {
    id: root

    property real radius: Theme.radiusCard
    property bool small: false

    anchors.fill: parent
    z: -1

    RectangularShadow {
        anchors.fill: parent
        visible: !root.small
        radius: root.radius
        offset.y: Theme.shadowOffset
        blur: Theme.shadowBlur
        color: Theme.shadow
    }
    RectangularShadow {
        anchors.fill: parent
        radius: root.radius
        offset.y: Theme.shadowNearOffset
        blur: root.small ? Theme.shadowNearBlur : Theme.shadowNearPanelBlur
        color: Theme.shadowNear
    }
}
