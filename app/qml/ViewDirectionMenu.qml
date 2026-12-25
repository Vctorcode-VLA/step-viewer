// 手机上视图定向的菜单：两行四列。位置由使用者给，放不下时留在页面里
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import StepViewer

Popup {
    id: root

    required property ModelViewportItem viewport

    popupType: Popup.Item
    focus: true
    modal: true
    dim: false
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    padding: Theme.space6 + Theme.lineWidth
    // 窗口里状态栏、导航条占的地方也要让开
    topMargin: Theme.popupPageMargin + (Overlay.overlay?.SafeArea.margins.top ?? 0)
    bottomMargin: Theme.popupPageMargin + (Overlay.overlay?.SafeArea.margins.bottom ?? 0)
    leftMargin: Theme.popupPageMargin + (Overlay.overlay?.SafeArea.margins.left ?? 0)
    rightMargin: Theme.popupPageMargin + (Overlay.overlay?.SafeArea.margins.right ?? 0)

    background: Rectangle {
        radius: Theme.radiusCard
        color: Theme.surface
        border.width: Theme.lineWidth
        border.color: Theme.border

        DropShadow {}
    }

    contentItem: Grid {
        columns: 4

        Repeater {
            model: [
                { name: "前视", direction: ModelViewportItem.FrontView },
                { name: "后视", direction: ModelViewportItem.BackView },
                { name: "左视", direction: ModelViewportItem.LeftView },
                { name: "右视", direction: ModelViewportItem.RightView },
                { name: "上视", direction: ModelViewportItem.TopView },
                { name: "下视", direction: ModelViewportItem.BottomView },
                { name: "等轴测", direction: ModelViewportItem.IsometricView }
            ]

            delegate: AbstractButton {
                id: cell

                required property var modelData

                implicitWidth: Theme.viewCellWidth
                implicitHeight: Theme.viewCellHeight
                text: modelData.name

                background: Rectangle {
                    radius: Theme.radiusControl
                    color: cell.down ? Theme.surface3 : "transparent"
                }
                contentItem: AppText {
                    text: cell.text
                    horizontalAlignment: Text.AlignHCenter
                }
                onClicked: {
                    root.viewport.showStandardView(cell.modelData.direction)
                    root.close()
                }
            }
        }
    }
}
