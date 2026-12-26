// 展开子菜单的菜单条目，右边有一个小箭头。用作 PopupMenu 的 delegate，文字取自子菜单的 title
import QtQuick
import StepViewer

MenuEntry {
    id: control

    arrow: AppIcon {
        x: control.width - width - control.rightPadding
        anchors.verticalCenter: parent.verticalCenter
        name: "chev-right"
        size: Theme.iconSmall
        color: Theme.text3
    }
}
