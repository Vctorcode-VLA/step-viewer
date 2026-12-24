// 浮在视图顶部的工具条：适合窗口、文件颜色、剖切、测量、视图定向
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import StepViewer

Rectangle {
    id: root

    required property ModelViewportItem viewport
    required property MeasureTool measure
    readonly property bool menuOpen: viewMenu.visible

    implicitWidth: row.width + 2 * (Theme.space4 + Theme.lineWidth)
    implicitHeight: row.height + 2 * (Theme.space4 + Theme.lineWidth)
    radius: Theme.radiusCard
    color: Theme.surface
    border.width: Theme.lineWidth
    border.color: Theme.border

    DropShadow {}

    Row {
        id: row
        anchors.centerIn: parent
        spacing: Theme.space4

        IconButton {
            iconName: "fit"
            iconColor: Theme.text
            onClicked: root.viewport.fitToView()
        }
        IconButton {
            iconName: "palette"
            iconColor: Theme.text
            engaged: AppSettings.fileColorsShown
            tip: "文件颜色"
            onClicked: AppSettings.fileColorsShown = !AppSettings.fileColorsShown
        }
        IconButton {
            iconName: "section"
            iconColor: Theme.text
            engaged: root.viewport.sectionEnabled
            tip: "剖切"
            onClicked: root.viewport.sectionEnabled = !root.viewport.sectionEnabled
        }
        IconButton {
            iconName: "measure"
            iconColor: Theme.text
            engaged: root.measure.active
            tip: "测量"
            onClicked: root.measure.active = !root.measure.active
        }
        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: Theme.lineWidth
            height: Theme.separatorHeight
            color: Theme.border
        }
        ActionButton {
            id: orientButton
            kind: "ghost"
            ghostColor: Theme.text
            iconName: "cube"
            trailingIconName: "chev-down"
            text: "视图定向"
            onClicked: viewMenu.visible ? viewMenu.close() : viewMenu.open()
        }
    }

    PopupMenu {
        id: viewMenu
        x: (root.width - width) / 2
        y: root.height + Theme.space6
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent

        component ViewEntry: MenuEntry {
            property int direction
            onTriggered: root.viewport.showStandardView(direction)
        }

        ViewEntry { text: "前视"; keyHint: "Ctrl+1"; direction: ModelViewportItem.FrontView }
        ViewEntry { text: "后视"; keyHint: "Ctrl+2"; direction: ModelViewportItem.BackView }
        ViewEntry { text: "左视"; keyHint: "Ctrl+3"; direction: ModelViewportItem.LeftView }
        ViewEntry { text: "右视"; keyHint: "Ctrl+4"; direction: ModelViewportItem.RightView }
        ViewEntry { text: "上视"; keyHint: "Ctrl+5"; direction: ModelViewportItem.TopView }
        ViewEntry { text: "下视"; keyHint: "Ctrl+6"; direction: ModelViewportItem.BottomView }
        ViewEntry { text: "等轴测"; keyHint: "Ctrl+7"; direction: ModelViewportItem.IsometricView }
    }
}
