// 侧栏和“移动到”列表里的一行：展开箭头、图标、名称、数量
import QtQuick
import StepViewer

Rectangle {
    id: root

    property string name
    property string iconName: "folder"
    property string countText
    property int depth: 0
    property bool hasTwisty: true // 是否留出展开箭头的位置
    property bool hasChildren: false
    property bool expanded: false
    property bool selected: false
    signal clicked()
    signal doubleClicked()
    signal contextRequested()
    signal toggled()

    implicitHeight: Theme.treeItemHeight
    radius: Theme.radiusControl
    color: selected ? Theme.accentTreeSelected : Theme.hoverEffects && hover.hovered ? Theme.surface3 : "transparent"

    HoverHandler { id: hover }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: mouse => {
            if (mouse.button === Qt.RightButton)
                root.contextRequested()
            else
                root.clicked()
        }
        onDoubleClicked: mouse => {
            if (mouse.button === Qt.LeftButton)
                root.doubleClicked()
        }
    }

    Item {
        id: twisty
        anchors { left: parent.left; leftMargin: Theme.space8 + root.depth * Theme.treeIndent }
        width: root.hasTwisty ? Theme.iconSmall + Theme.space4 : 0
        height: parent.height

        AppIcon {
            anchors.verticalCenter: parent.verticalCenter
            visible: root.hasTwisty && root.hasChildren
            name: root.expanded ? "chev-down" : "chev-right"
            size: Theme.iconSmall
            color: Theme.text3
        }
        // 手机上箭头太窄，从行的左端到图标的右端都算
        MouseArea {
            anchors.fill: parent
            anchors.leftMargin: Theme.phone ? -twisty.x : 0
            anchors.rightMargin: Theme.phone ? -itemIcon.width : 0
            enabled: root.hasTwisty && root.hasChildren
            onClicked: root.toggled()
        }
    }

    AppIcon {
        id: itemIcon
        anchors { left: twisty.right; verticalCenter: parent.verticalCenter }
        name: root.iconName
        color: root.selected ? Theme.accent : Theme.text2
    }

    AppText {
        anchors {
            left: itemIcon.right
            leftMargin: Theme.space8
            right: count.left
            rightMargin: root.countText ? Theme.space8 : 0
            verticalCenter: parent.verticalCenter
        }
        text: root.name
        elide: Text.ElideRight
        font.weight: root.selected ? Font.DemiBold : Font.Normal
    }

    AppText {
        id: count
        anchors { right: parent.right; rightMargin: Theme.space8; verticalCenter: parent.verticalCenter }
        text: root.countText
        color: Theme.text3
        font.pixelSize: Theme.fontSmall
    }
}
