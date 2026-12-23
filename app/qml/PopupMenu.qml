// 弹出菜单。条目用 MenuEntry，分隔线用 MenuRule
import QtQuick
import QtQuick.Controls.Basic
import StepViewer

Menu {
    popupType: Popup.Item
    implicitWidth: Theme.menuWidth
    padding: Theme.menuPadding
    margins: Theme.space4

    background: Rectangle {
        implicitWidth: Theme.menuWidth
        radius: Theme.radiusMenu
        color: Theme.surface
        border.width: Theme.lineWidth
        border.color: Theme.border

        DropShadow { radius: Theme.radiusMenu }
    }
}
