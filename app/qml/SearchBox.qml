// 搜索框。使用者把搜索词绑到 value，并在 valueEdited 里写回去
import QtQuick
import QtQuick.Controls.Basic
import StepViewer

Rectangle {
    id: root

    property string value // 外部的搜索词；外部清掉它时框里的文字跟着清
    property string placeholderText
    property string keyHint // 框里没有文字时右侧显示的快捷键
    property string countText // 框里有文字时清除按钮左边显示的数量
    readonly property bool editing: field.activeFocus
    signal valueEdited(string text)
    signal dismissed() // 按 Esc 清空并放开了焦点

    function focusInput() {
        field.forceActiveFocus()
        field.selectAll()
    }

    function releaseFocus() {
        field.focus = false
    }

    onValueChanged: {
        if (field.text !== value)
            field.text = value
    }

    implicitWidth: Theme.searchWidth
    implicitHeight: Theme.controlHeight
    radius: Theme.radiusControl
    color: Theme.surface2
    border.width: Theme.lineWidth
    border.color: field.activeFocus ? Theme.accent : Theme.border

    Rectangle {
        anchors.fill: parent
        anchors.margins: -border.width
        visible: field.activeFocus
        radius: parent.radius + border.width
        color: "transparent"
        border.width: 3 * Theme.lineWidth
        border.color: Theme.accentFocusRing
    }

    MouseArea {
        anchors.fill: parent
        cursorShape: Qt.IBeamCursor
        onClicked: field.forceActiveFocus()
    }

    AppIcon {
        id: searchIcon
        anchors { left: parent.left; leftMargin: Theme.searchPadding; verticalCenter: parent.verticalCenter }
        name: "search"
        size: Theme.searchIconSize
        color: Theme.text3
    }

    TextField {
        id: field
        anchors {
            left: searchIcon.right
            leftMargin: Theme.searchIconGap
            right: hint.visible ? hint.left : count.visible ? count.left
                   : clearButton.visible ? clearButton.left : parent.right
            rightMargin: count.visible ? Theme.searchIconGap : Theme.space4
            top: parent.top
            bottom: parent.bottom
        }
        padding: 0
        verticalAlignment: TextInput.AlignVCenter
        font.pixelSize: Theme.fontBody
        color: Theme.text
        placeholderText: root.placeholderText
        placeholderTextColor: Theme.text3
        selectionColor: Theme.accent
        selectedTextColor: Theme.accentText
        selectByMouse: true
        background: null
        text: root.value
        onTextEdited: root.valueEdited(text)
        Keys.onEscapePressed: {
            root.valueEdited("")
            focus = false
            root.dismissed()
        }
    }

    AppText {
        id: hint
        anchors { right: parent.right; rightMargin: Theme.space10; verticalCenter: parent.verticalCenter }
        visible: field.text.length === 0
        text: root.keyHint
        color: Theme.text3
        font.pixelSize: Theme.fontTiny
    }

    AppText {
        id: count
        anchors {
            right: parent.right
            rightMargin: Theme.searchPadding + Theme.searchClearIconSize + Theme.searchIconGap
            verticalCenter: parent.verticalCenter
        }
        visible: field.text.length > 0 && text.length > 0
        text: root.countText
        color: Theme.text3
        font.pixelSize: Theme.fontCaption
    }

    IconButton {
        id: clearButton
        anchors { right: parent.right; rightMargin: Theme.searchClearMargin; verticalCenter: parent.verticalCenter }
        visible: field.text.length > 0
        size: Theme.searchClearSize
        iconSize: Theme.searchClearIconSize
        iconName: "close"
        tip: Theme.phone ? "清除" : ""
        iconColor: Theme.text3
        onClicked: {
            root.valueEdited("")
            field.forceActiveFocus()
        }
    }
}
