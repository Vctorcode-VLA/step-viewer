// 右键菜单里“加入加工区”的子菜单：列出各加工区，最后是“新建加工区…”。
// 放进 PopupMenu 里用，那个菜单的 delegate 用 SubmenuEntry。两个信号都在菜单处理完这次点击之后才发
pragma ComponentBehavior: Bound

import QtQuick
import QtQml.Models
import StepViewer

PopupMenu {
    id: menu

    required property MachiningZones machining
    readonly property bool hasZones: machining.zones.length > 0
    signal zonePicked(int zoneId)
    signal newZoneRequested()

    title: "加入加工区"

    // 用 Repeater 的话，加工区更新后重建的条目会排到“新建加工区…”后面
    Instantiator {
        model: menu.machining.zones
        onObjectAdded: (index, object) => menu.insertItem(index, object)
        onObjectRemoved: (index, object) => menu.removeItem(object)

        delegate: MenuEntry {
            id: entry

            required property var modelData

            text: zoneName.elidedText
            iconName: "box"
            // 放入后 zones 会更新，这些条目随之重建，要等这次点击处理完
            onTriggered: Qt.callLater(menu.zonePicked, modelData.zoneId)

            TextMetrics {
                id: zoneName
                text: entry.modelData.name
                font.pixelSize: Theme.fontBody
                elide: Text.ElideRight
                elideWidth: Theme.menuWidth - 2 * Theme.menuPadding - 2 * Theme.menuEntryPadding
                            - Theme.menuIconSize - Theme.menuEntryGap
            }
        }
    }
    MenuRule {
        visible: menu.hasZones
        height: menu.hasZones ? implicitHeight : 0
    }
    MenuEntry {
        text: "新建加工区…"
        iconName: "plus"
        onTriggered: Qt.callLater(menu.newZoneRequested)
    }
}
