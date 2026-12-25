// 弹出菜单。条目用 MenuEntry，分隔线用 MenuRule。
// 手机上点菜单外面只关菜单，不会同时点到下面的东西
import QtQuick
import QtQuick.Controls.Basic
import StepViewer

Menu {
    popupType: Popup.Item
    implicitWidth: Theme.menuWidth
    padding: Theme.menuPadding
    margins: Theme.space4
    // 手机上菜单要留在页面里，窗口里状态栏、导航条占的地方也要让开；undefined 时由 margins 决定
    topMargin: Theme.phone ? Theme.popupPageMargin + (Overlay.overlay?.SafeArea.margins.top ?? 0) : undefined
    bottomMargin: Theme.phone ? Theme.popupPageMargin + (Overlay.overlay?.SafeArea.margins.bottom ?? 0) : undefined
    leftMargin: Theme.phone ? Theme.popupPageMargin + (Overlay.overlay?.SafeArea.margins.left ?? 0) : undefined
    rightMargin: Theme.phone ? Theme.popupPageMargin + (Overlay.overlay?.SafeArea.margins.right ?? 0) : undefined
    modal: Theme.phone
    dim: false
    closePolicy: Theme.phone ? Popup.CloseOnEscape | Popup.CloseOnPressOutside : undefined

    background: Rectangle {
        implicitWidth: Theme.menuWidth
        radius: Theme.radiusMenu
        color: Theme.surface
        border.width: Theme.lineWidth
        border.color: Theme.border

        DropShadow { radius: Theme.radiusMenu }
    }
}
