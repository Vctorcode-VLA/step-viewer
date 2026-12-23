// 搜索框。内容与 library.searchText 双向同步：切换文件夹时文件库会清掉它
import QtQuick
import QtQuick.Controls.Basic
import StepViewer

Rectangle {
    id: root

    required property FileLibrary library
    readonly property bool editing: field.activeFocus

    function focusInput() {
        field.forceActiveFocus()
        field.selectAll()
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
        anchors { left: parent.left; leftMargin: Theme.space10; verticalCenter: parent.verticalCenter }
        name: "search"
        color: Theme.text3
    }

    TextField {
        id: field
        anchors {
            left: searchIcon.right
            leftMargin: Theme.space8
            right: hint.visible ? hint.left : clearButton.visible ? clearButton.left : parent.right
            rightMargin: Theme.space4
            top: parent.top
            bottom: parent.bottom
        }
        padding: 0
        verticalAlignment: TextInput.AlignVCenter
        font.pixelSize: Theme.fontBody
        color: Theme.text
        placeholderText: "搜索文件名"
        placeholderTextColor: Theme.text3
        selectionColor: Theme.accent
        selectedTextColor: Theme.accentText
        selectByMouse: true
        background: null
        text: root.library.searchText
        onTextEdited: root.library.searchText = text
        Keys.onEscapePressed: {
            root.library.searchText = ""
            focus = false
        }
    }

    AppText {
        id: hint
        anchors { right: parent.right; rightMargin: Theme.space10; verticalCenter: parent.verticalCenter }
        visible: field.text.length === 0
        text: "Ctrl+F"
        color: Theme.text3
        font.pixelSize: Theme.fontTiny
    }

    IconButton {
        id: clearButton
        anchors { right: parent.right; rightMargin: Theme.space4; verticalCenter: parent.verticalCenter }
        visible: field.text.length > 0
        size: Theme.smallIconButton
        iconName: "close"
        iconColor: Theme.text3
        onClicked: {
            root.library.searchText = ""
            field.forceActiveFocus()
        }
    }

    Connections {
        target: root.library
        function onSearchTextChanged() {
            if (field.text !== root.library.searchText)
                field.text = root.library.searchText
        }
    }
}
