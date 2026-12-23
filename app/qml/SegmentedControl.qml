// 分段选择。options 的每项是 { value, label } 或 { value, icon }
pragma ComponentBehavior: Bound

import QtQuick
import StepViewer

Rectangle {
    id: root

    property var options: []
    property string value
    signal picked(string value)

    implicitWidth: row.implicitWidth + 2 * Theme.space2
    implicitHeight: Theme.controlHeight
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

                width: iconOnly ? Theme.iconSize + 2 * Theme.radiusSegment
                                : label.implicitWidth + 2 * Theme.space10
                height: Theme.smallControlHeight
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
                }
                AppIcon {
                    anchors.centerIn: parent
                    visible: segment.iconOnly
                    name: segment.modelData.icon ?? ""
                    color: segment.selected ? Theme.text : Theme.text2
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: root.picked(segment.modelData.value)
                }
            }
        }
    }
}
