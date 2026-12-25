// 单行输入框，有焦点时带强调色的外框
import QtQuick
import QtQuick.Controls.Basic
import StepViewer

TextField {
    id: control

    implicitHeight: Theme.smallControlHeight
    padding: 0
    leftPadding: Theme.inputPadding
    rightPadding: Theme.inputPadding
    verticalAlignment: TextInput.AlignVCenter
    font.pixelSize: Theme.fontBody
    color: Theme.text
    placeholderTextColor: Theme.text3
    selectionColor: Theme.accent
    selectedTextColor: Theme.accentText
    selectByMouse: true

    background: Rectangle {
        radius: Theme.radiusControl
        color: Theme.surface
        border.width: Theme.lineWidth
        border.color: control.activeFocus ? Theme.accent : Theme.borderStrong

        Rectangle {
            anchors.fill: parent
            anchors.margins: -border.width
            visible: control.activeFocus
            radius: parent.radius + border.width
            color: "transparent"
            border.width: 3 * Theme.lineWidth
            border.color: Theme.accentFocusRing
        }
    }
}
