// 菜单条目：图标（或打勾位置）、文字、右侧的快捷键提示
import QtQuick
import QtQuick.Controls.Basic
import StepViewer

MenuItem {
    id: control

    property string iconName // 空字符串时留出图标的位置
    property string keyHint
    property bool danger: false

    implicitWidth: Theme.menuWidth - 2 * Theme.menuPadding
    implicitHeight: Theme.menuItemHeight
    padding: 0
    leftPadding: Theme.menuEntryPadding
    rightPadding: Theme.menuEntryPadding
    indicator: null
    arrow: null

    contentItem: Item {
        AppIcon {
            id: entryIcon
            anchors { left: parent.left; verticalCenter: parent.verticalCenter }
            name: control.iconName
            size: Theme.menuIconSize
            color: !control.enabled ? Theme.text3 : control.danger ? Theme.danger : Theme.text2
        }
        AppText {
            anchors { left: entryIcon.right; leftMargin: Theme.menuEntryGap; verticalCenter: parent.verticalCenter }
            text: control.text
            color: !control.enabled ? Theme.text3 : control.danger ? Theme.danger : Theme.text
        }
        AppText {
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            text: control.keyHint
            color: Theme.text3
            font.pixelSize: Theme.fontTiny
        }
    }

    background: Rectangle {
        radius: Theme.radiusItem
        color: control.highlighted ? Theme.surface2 : "transparent"
    }
}
