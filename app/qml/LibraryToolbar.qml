// 文件库的工具栏：面包屑、搜索、排序、网格和列表切换、导入、加工区一栏的开关
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import StepViewer

Item {
    id: root

    required property FileLibrary library
    readonly property bool searchEditing: search.editing
    readonly property bool menuOpen: sortMenu.visible
    signal importRequested()

    function focusSearch() {
        search.focusInput()
    }

    implicitHeight: Theme.toolbarHeight

    // 路径太长时保留靠后的部分
    Item {
        anchors {
            left: parent.left
            leftMargin: Theme.space20
            right: tools.left
            rightMargin: Theme.space10
            top: parent.top
            bottom: parent.bottom
        }
        clip: true

        Row {
            id: crumbs
            x: Math.min(0, parent.width - width)
            height: parent.height
            spacing: Theme.space6

            Repeater {
                model: [{ folderId: 0, name: "全部文件" }].concat(root.library.currentPath)

                delegate: Row {
                    id: crumb

                    required property var modelData
                    required property int index
                    readonly property bool current: index === root.library.currentPath.length

                    height: crumbs.height
                    spacing: Theme.space6

                    AppIcon {
                        anchors.verticalCenter: parent.verticalCenter
                        visible: crumb.index > 0
                        name: "chev-right"
                        size: Theme.iconSmall
                        color: Theme.text3
                    }
                    AppText {
                        width: Math.min(implicitWidth, Theme.crumbMaxWidth)
                        height: parent.height
                        text: crumb.modelData.name
                        elide: Text.ElideRight
                        color: crumb.current || crumbHover.hovered ? Theme.text : Theme.text2
                        font.pixelSize: Theme.fontTitle
                        font.weight: crumb.current ? Font.DemiBold : Font.Normal

                        HoverHandler {
                            id: crumbHover
                            enabled: !crumb.current
                            cursorShape: Qt.PointingHandCursor
                        }
                        TapHandler {
                            enabled: !crumb.current
                            onTapped: root.library.openFolder(crumb.modelData.folderId)
                        }
                    }
                }
            }
        }
    }

    Row {
        id: tools
        anchors { right: parent.right; rightMargin: Theme.space20; verticalCenter: parent.verticalCenter }
        spacing: Theme.space10

        SearchBox {
            id: search
            value: root.library.searchText
            placeholderText: "搜索文件名"
            keyHint: "Ctrl+F"
            onValueEdited: text => root.library.searchText = text
        }

        ActionButton {
            id: sortButton
            kind: "ghost"
            iconName: "sort"
            trailingIconName: "chev-down"
            text: AppSettings.sortKey === "time" ? "导入时间" : AppSettings.sortKey === "size" ? "大小" : "名称"
            onClicked: sortMenu.visible ? sortMenu.close() : sortMenu.open()

            PopupMenu {
                id: sortMenu
                x: parent.width - width
                y: parent.height + Theme.space6
                closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent

                MenuEntry {
                    text: "名称"
                    iconName: AppSettings.sortKey === "name" ? "check" : ""
                    onTriggered: AppSettings.sortKey = "name"
                }
                MenuEntry {
                    text: "导入时间"
                    iconName: AppSettings.sortKey === "time" ? "check" : ""
                    onTriggered: AppSettings.sortKey = "time"
                }
                MenuEntry {
                    text: "大小"
                    iconName: AppSettings.sortKey === "size" ? "check" : ""
                    onTriggered: AppSettings.sortKey = "size"
                }
                MenuRule {}
                MenuEntry {
                    text: "升序"
                    iconName: AppSettings.sortDescending ? "" : "check"
                    onTriggered: AppSettings.sortDescending = false
                }
                MenuEntry {
                    text: "降序"
                    iconName: AppSettings.sortDescending ? "check" : ""
                    onTriggered: AppSettings.sortDescending = true
                }
            }
        }

        SegmentedControl {
            options: [{ value: "grid", icon: "grid" }, { value: "list", icon: "list" }]
            value: AppSettings.viewMode
            onPicked: value => AppSettings.viewMode = value
        }

        ActionButton {
            kind: "primary"
            iconName: "import"
            text: "导入"
            onClicked: root.importRequested()
        }

        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: Theme.lineWidth
            height: Theme.separatorHeight
            color: Theme.border
        }

        IconButton {
            iconName: "panel-right"
            engaged: AppSettings.machiningPanelVisible
            tip: "加工区"
            onClicked: AppSettings.machiningPanelVisible = !AppSettings.machiningPanelVisible
        }
    }

    Rectangle {
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: Theme.lineWidth
        color: Theme.border
    }
}
