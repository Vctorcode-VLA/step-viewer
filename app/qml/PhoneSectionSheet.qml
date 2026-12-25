// 手机的剖切条，两行：方向、反向、关闭；滑块和数值框
import QtQuick
import StepViewer

Rectangle {
    id: root

    required property ModelViewportItem viewport
    property bool landscape: false // 横屏时在左边一列里，内容窄一些
    readonly property int leftInset: landscape ? Theme.space12 : Theme.space16
    signal editingFinished() // 焦点应离开数值框

    implicitHeight: Theme.lineWidth + Theme.space2 + 2 * Theme.touchHeight + Theme.space8
    color: Theme.surface

    MouseArea {
        anchors.fill: parent
        z: -1
    }

    Rectangle {
        width: parent.width
        height: Theme.lineWidth
        color: Theme.border
    }

    Item {
        id: firstRow
        anchors { left: parent.left; right: parent.right; top: parent.top; topMargin: Theme.lineWidth + Theme.space2 }
        height: Theme.touchHeight

        SegmentedControl {
            id: axisControl
            anchors { left: parent.left; leftMargin: root.leftInset; verticalCenter: parent.verticalCenter }
            compact: true
            options: [
                { value: String(ModelViewportItem.SectionX), label: "X" },
                { value: String(ModelViewportItem.SectionY), label: "Y" },
                { value: String(ModelViewportItem.SectionZ), label: "Z" }
            ]
            value: String(root.viewport.sectionAxis)
            onPicked: value => {
                positionField.finishEditing()
                root.viewport.sectionAxis = Number(value)
            }
        }
        ActionButton {
            anchors { left: axisControl.right; leftMargin: Theme.space8; verticalCenter: parent.verticalCenter }
            // 画出的高度比可点的范围矮
            implicitHeight: Theme.touchHeight
            topInset: (Theme.touchHeight - Theme.buttonHeight) / 2
            bottomInset: topInset
            leftPadding: Theme.smallButtonPadding
            rightPadding: Theme.smallButtonPadding
            kind: "ghost"
            ghostColor: Theme.text
            iconName: "flip"
            text: "反向"
            onClicked: {
                positionField.finishEditing()
                root.viewport.sectionFlipped = !root.viewport.sectionFlipped
            }
        }
        // 靠右定位，横屏时一列刚好放下，前面的东西不能把它挤出去
        IconButton {
            anchors {
                right: parent.right
                rightMargin: root.landscape ? Theme.space2 : Theme.space4
                verticalCenter: parent.verticalCenter
            }
            iconName: "close"
            tip: "关闭剖切"
            onClicked: {
                positionField.finishEditing()
                root.viewport.sectionEnabled = false
            }
        }
    }

    Item {
        anchors { left: parent.left; right: parent.right; top: firstRow.bottom }
        height: Theme.touchHeight

        PositionSlider {
            anchors {
                left: parent.left
                leftMargin: root.leftInset
                right: positionField.left
                rightMargin: Theme.space12
            }
            height: parent.height
            from: root.viewport.sectionMinimum
            to: root.viewport.sectionMaximum
            value: root.viewport.sectionPosition
            onMoved: position => {
                positionField.finishEditing()
                root.viewport.sectionPosition = position
            }
        }
        SectionPositionField {
            id: positionField
            anchors {
                right: parent.right
                rightMargin: Theme.space4 + Theme.space12
                verticalCenter: parent.verticalCenter
            }
            viewport: root.viewport
            barVisible: root.visible
            onEditingEnded: root.editingFinished()
        }
    }
}
