// 分段选择。options 的每项是 { value, label } 或 { value, icon }，图标的可以带 tip，手机上长按显示
pragma ComponentBehavior: Bound

import QtQuick
import StepViewer

Rectangle {
    id: root

    property var options: []
    property string value
    property bool compact: false // 浮层里用的小号样式，每格等宽
    property bool fillWidth: false // 各格平分控件的宽度，这时宽度由使用者给
    signal picked(string value)

    implicitWidth: row.implicitWidth + 2 * Theme.space2
    implicitHeight: compact ? Theme.compactControlHeight : Theme.controlHeight
    radius: Theme.radiusSegment
    color: Theme.surface3

    Row {
        id: row
        anchors.centerIn: parent
        spacing: Theme.space2

        Repeater {
            model: root.options

            delegate: Rectangle {
                id: segment

                required property var modelData
                readonly property bool selected: modelData.value === root.value
                readonly property bool iconOnly: modelData.icon !== undefined

                width: root.fillWidth ? Math.floor((root.width - (root.options.length + 1) * Theme.space2)
                                                   / root.options.length)
                       : root.compact ? Theme.compactSegmentWidth
                       : iconOnly ? Theme.segmentIconWidth
                       : label.implicitWidth + 2 * Theme.space10
                height: root.compact ? Theme.compactSegmentHeight : Theme.smallControlHeight
                radius: Theme.radiusItem
                color: selected ? Theme.surface : "transparent"
                activeFocusOnTab: true
                border.width: activeFocus ? Theme.lineWidth : 0
                border.color: Theme.accent
                Keys.onSpacePressed: root.picked(modelData.value)

                DropShadow {
                    visible: segment.selected
                    small: true
                    radius: segment.radius
                }
                AppText {
                    id: label
                    anchors.centerIn: parent
                    visible: !segment.iconOnly
                    text: segment.modelData.label ?? ""
                    color: segment.selected ? Theme.text : Theme.text2
                    font.pixelSize: root.compact ? Theme.fontCompactSegment : Theme.fontBody
                    font.weight: root.compact ? Font.DemiBold : Font.Normal
                }
                AppIcon {
                    anchors.centerIn: parent
                    visible: segment.iconOnly
                    name: segment.modelData.icon ?? ""
                    size: Theme.segmentIconSize
                    color: segment.selected ? Theme.text : Theme.text2
                }
                MouseArea {
                    id: segmentArea

                    // 手机上格子上下的空白也能点
                    readonly property real overflow: Theme.phone ? Math.max(0, (Theme.touchHeight - segment.height) / 2) : 0

                    anchors.fill: parent
                    anchors.topMargin: -overflow
                    anchors.bottomMargin: -overflow
                    onClicked: root.picked(segment.modelData.value)
                    // 连接之后，长按再松开不算单击，所以电脑上不连接
                    Component.onCompleted: {
                        if (Theme.phone && segmentTip.text.length > 0)
                            pressAndHold.connect(segmentTip.showHeld)
                    }
                }
                ControlTip {
                    id: segmentTip
                    target: segment
                    text: segment.modelData.tip ?? ""
                    pressed: segmentArea.pressed
                }
            }
        }
    }
}
