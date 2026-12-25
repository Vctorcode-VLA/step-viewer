// 剖切时浮在视图工具条下面的剖切条：方向、反向、滑块、数值框、关闭
import QtQuick
import StepViewer

Rectangle {
    id: root

    required property ModelViewportItem viewport
    readonly property bool editing: positionField.editing // 数值框有焦点
    signal editingFinished() // 焦点应离开数值框

    // 去动条上的其他控件之前
    function finishEditing() {
        positionField.finishEditing()
    }

    implicitWidth: row.width + Theme.space10 + Theme.lineWidth + Theme.space6
    implicitHeight: row.height + 2 * Theme.space6
    radius: Theme.radiusCard
    color: Theme.surface
    border.width: Theme.lineWidth
    border.color: Theme.border

    DropShadow {}

    Row {
        id: row
        x: Theme.space10 + Theme.lineWidth
        anchors.verticalCenter: parent.verticalCenter
        spacing: Theme.space8

        AppIcon {
            anchors.verticalCenter: parent.verticalCenter
            name: "section"
            color: Theme.accent
        }
        SegmentedControl {
            anchors.verticalCenter: parent.verticalCenter
            compact: true
            options: [
                { value: String(ModelViewportItem.SectionX), label: "X" },
                { value: String(ModelViewportItem.SectionY), label: "Y" },
                { value: String(ModelViewportItem.SectionZ), label: "Z" }
            ]
            value: String(root.viewport.sectionAxis)
            onPicked: value => {
                root.finishEditing()
                root.viewport.sectionAxis = Number(value)
            }
        }
        IconButton {
            size: Theme.smallButtonHeight
            iconName: "flip"
            iconColor: Theme.text
            engaged: root.viewport.sectionFlipped
            tip: "反向"
            onClicked: {
                root.finishEditing()
                root.viewport.sectionFlipped = !root.viewport.sectionFlipped
            }
        }
        PositionSlider {
            from: root.viewport.sectionMinimum
            to: root.viewport.sectionMaximum
            value: root.viewport.sectionPosition
            onMoved: position => {
                root.finishEditing()
                root.viewport.sectionPosition = position
            }
        }
        SectionPositionField {
            id: positionField
            viewport: root.viewport
            barVisible: root.visible
            onEditingEnded: root.editingFinished()
        }
        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: Theme.lineWidth
            height: Theme.separatorHeight
            color: Theme.border
        }
        IconButton {
            size: Theme.smallButtonHeight
            iconName: "close"
            iconColor: Theme.text
            tip: "关闭剖切"
            onClicked: {
                root.finishEditing()
                root.viewport.sectionEnabled = false
            }
        }
    }
}
