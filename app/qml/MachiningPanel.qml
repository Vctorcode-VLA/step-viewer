// 窗口右侧的加工区一栏：各加工区和里面登记的零件。文件库页和查看页各放一个，内容是同一份
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import StepViewer

Item {
    id: panel

    required property MachiningZones machining
    required property MachiningDialogs dialogs
    property int headerHeight: Theme.toolbarHeight
    // 正在这一栏里改数量或备注，或开着加工区的菜单。页面据此停用自己的快捷键，否则回车会被页面拿走
    readonly property bool editing: (focusedInput?.activeFocus ?? false) || zoneMenu.visible
    readonly property bool dialogOpen: confirmDialog.visible
    readonly property bool hasError: machining.errorText.length > 0 // 不看 banner.visible，原因同 MachiningZoneTitle 的 showsHint
    property Item focusedInput: null // 最近得到焦点的输入框，它所在的行没了时变成 null
    // 正拖到哪一行上。同一个加工区的各行一起变样子
    property Item dropRow: null
    readonly property int dropZoneId: dropRow?.zoneId ?? 0
    readonly property string dropText: dropRow?.draggedText ?? ""
    readonly property var dropKeys: ["step-viewer/library-files", "step-viewer/assembly-parts"]

    // 把焦点交还给页面。正在改的数量或备注由此提交
    function returnFocus() {
        parent.forceActiveFocus()
    }

    function askDeleteZone(zoneId) {
        const zone = machining.zones.find(item => item.zoneId === zoneId)
        if (!zone)
            return
        const items = zone.kindCount > 0 ? `区里登记的 ${zone.kindCount} 种零件会一并去掉。` : ""
        confirmDialog.ask(`删除加工区“${zone.name}”？`, `${items}文件库里的文件不受影响。`, "删除", true,
                          () => machining.deleteZone(zoneId))
    }

    width: Theme.machiningPanelWidth
    onVisibleChanged: {
        if (!visible && focusedInput?.activeFocus)
            focusedInput.focus = false // 看不见的框不能继续接收按键
    }

    // 点在空白处
    MouseArea {
        anchors.fill: parent
        onPressed: panel.returnFocus()
    }

    // 还没有加工区时，拖到这一栏的哪里都是新建一个；有了以后要拖到某个加工区上
    DropArea {
        id: newZoneDropArea
        anchors.fill: parent
        enabled: panel.machining.zoneCount === 0
        keys: panel.dropKeys
        onDropped: drop => {
            const { addToZone, items } = drop.source
            drop.accept()
            Qt.callLater(panel.dialogs.newZoneThen, zoneId => addToZone(zoneId, items)) // 等拖动结束再打开对话框
        }
    }

    Item {
        id: panelHeader
        anchors { left: parent.left; right: parent.right; top: parent.top }
        height: panel.headerHeight

        AppText {
            anchors { left: parent.left; leftMargin: Theme.space16; verticalCenter: parent.verticalCenter }
            text: "加工区"
            font.pixelSize: Theme.fontDoc
            font.weight: Font.DemiBold
        }
        Row {
            anchors { right: parent.right; rightMargin: Theme.space10; verticalCenter: parent.verticalCenter }
            spacing: Theme.space6

            ActionButton {
                implicitHeight: Theme.smallButtonHeight
                leftPadding: Theme.smallButtonPadding
                rightPadding: Theme.smallButtonPadding
                kind: "ghost"
                iconName: "plus"
                text: "新建"
                onClicked: {
                    panel.returnFocus()
                    panel.dialogs.newZone([])
                }
            }
            ActionButton {
                implicitHeight: Theme.smallButtonHeight
                leftPadding: Theme.smallButtonPadding
                rightPadding: Theme.smallButtonPadding
                kind: "primary"
                iconName: "export"
                text: "导出"
                enabled: panel.machining.kindCount > 0
                onClicked: {
                    panel.returnFocus()
                    panel.dialogs.exportZones(0)
                }
            }
        }
        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: Theme.lineWidth
            color: Theme.border
        }
    }

    ListView {
        id: list
        anchors { left: parent.left; right: parent.right; top: panelHeader.bottom; bottom: panel.hasError ? banner.top : panelFooter.top }
        anchors.bottomMargin: panel.hasError ? Theme.space8 : 0

        function showRow(index) {
            positionViewAtIndex(index, ListView.Contain)
        }

        topMargin: Theme.space10
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        acceptedButtons: Qt.NoButton
        model: panel.machining.rows
        ScrollBar.vertical: ScrollThumb {
            onPressedChanged: {
                if (pressed && panel.editing)
                    panel.returnFocus()
            }
        }
        // 滚出去的行会销毁，正在改的内容先提交
        onMovementStarted: {
            if (panel.editing)
                panel.returnFocus()
        }

        delegate: Item {
            id: row

            // 列表的角色逐个声明，不经过 model：行移走时 model 先变成 null，用到它的绑定会报错
            required property int index
            required property bool isZone
            required property int zoneId
            required property bool isLastInZone
            required property string name
            required property string process
            required property string material
            required property bool expanded
            required property int kindCount
            required property int pieceCount
            required property int itemId
            required property string origin
            required property int quantity
            required property string note
            required property url thumbnailUrl
            readonly property bool isTarget: panel.dropZoneId === zoneId
            readonly property string draggedText: {
                const source = dropArea.drag.source
                return source ? `${source.items.length} ${source.unit}` : ""
            }

            width: list.width
            height: card.height + (isLastInZone ? Theme.space10 : 0) // 卡片之间的间距

            DropArea {
                id: dropArea
                anchors.fill: card
                keys: panel.dropKeys
                onContainsDragChanged: {
                    if (containsDrag)
                        panel.dropRow = row
                    else if (panel.dropRow === row) // 可能已经先进了另一行
                        panel.dropRow = null
                }
                onDropped: drop => {
                    drop.accept()
                    drop.source.addToZone(row.zoneId, drop.source.items)
                }
            }

            Item {
                id: card
                x: Theme.space10
                width: parent.width - 2 * Theme.space10
                height: content.height + (row.isLastInZone ? Theme.space6 : 0)

                // 一张卡片由几行各画一段拼成：边框向没有边的那一侧多画一截，再裁掉
                Item {
                    anchors.fill: parent
                    clip: true

                    Rectangle {
                        anchors {
                            fill: parent
                            topMargin: row.isZone ? 0 : -2 * radius
                            bottomMargin: row.isLastInZone ? 0 : -2 * radius
                        }
                        radius: Theme.radiusCard
                        color: row.isTarget ? Theme.accentDrop : Theme.surface
                        border.width: row.isTarget ? Theme.zoneDropBorder : Theme.lineWidth
                        border.color: row.isTarget ? Theme.accent : Theme.border
                    }
                }
                Loader {
                    id: content
                    width: parent.width
                    sourceComponent: row.isZone ? zoneTitle : itemRow
                }
            }

            Component {
                id: zoneTitle

                MachiningZoneTitle {
                    zone: row
                    dropText: row.isTarget ? panel.dropText : ""
                    onToggled: {
                        panel.returnFocus()
                        panel.machining.toggleExpanded(row.zoneId)
                    }
                    onMenuRequested: anchor => {
                        panel.returnFocus()
                        zoneMenu.zoneId = row.zoneId
                        zoneMenu.canExport = row.kindCount > 0
                        zoneMenu.popup(anchor, anchor.width - zoneMenu.width, anchor.height + Theme.space4)
                    }
                }
            }
            Component {
                id: itemRow

                Item {
                    implicitHeight: itemContent.implicitHeight + Theme.space2

                    MachiningItemRow {
                        id: itemContent
                        anchors { fill: parent; topMargin: Theme.space2; leftMargin: Theme.space6; rightMargin: Theme.space6 }
                        item: row
                        onQuantityCommitted: quantity => panel.machining.setQuantity(row.itemId, quantity)
                        onNoteCommitted: note => panel.machining.setNote(row.itemId, note)
                        onRemoveRequested: {
                            panel.returnFocus() // 先提交正在改的，否则这一行销毁时才提交
                            panel.machining.removeItem(row.itemId)
                        }
                        onInputFocused: input => {
                            panel.focusedInput = input
                            Qt.callLater(list.showRow, row.index)
                        }
                        onFinished: panel.returnFocus()
                    }
                }
            }
        }
    }

    Column {
        anchors {
            left: parent.left
            leftMargin: Theme.machiningEmptyPadding
            right: parent.right
            rightMargin: Theme.machiningEmptyPadding
            verticalCenter: list.verticalCenter
        }
        visible: panel.machining.zoneCount === 0
        spacing: Theme.space8

        AppIcon {
            anchors.horizontalCenter: parent.horizontalCenter
            name: "cube"
            size: Theme.iconHuge
            color: newZoneDropArea.containsDrag ? Theme.accent : Theme.text3
        }
        AppText {
            anchors.horizontalCenter: parent.horizontalCenter
            text: newZoneDropArea.containsDrag ? "松开，放进新的加工区" : "还没有加工区"
            font.pixelSize: Theme.fontTitle
            font.weight: Font.DemiBold
        }
        AppText {
            width: parent.width
            bottomPadding: Theme.space10
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            text: "加工区是一张清单：把要用同一种工艺、同一种材料加工的零件放在一起，核对后导出成文件夹和 BOM 表"
            color: Theme.text3
            font.pixelSize: Theme.fontSmall
        }
        ActionButton {
            anchors.horizontalCenter: parent.horizontalCenter
            kind: "primary"
            iconName: "plus"
            text: "新建加工区"
            onClicked: panel.dialogs.newZone([])
        }
    }

    MessageBanner {
        id: banner
        anchors {
            left: parent.left
            leftMargin: Theme.space10
            right: parent.right
            rightMargin: Theme.space10
            bottom: panelFooter.top
            bottomMargin: Theme.space8
        }
        message: panel.machining.errorText
        onDismissed: panel.machining.clearError()
    }

    Item {
        id: panelFooter
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: Theme.machiningFooterHeight

        Rectangle {
            width: parent.width
            height: Theme.lineWidth
            color: Theme.border
        }
        AppText {
            anchors { left: parent.left; leftMargin: Theme.space16; verticalCenter: parent.verticalCenter }
            text: {
                const zones = `${panel.machining.zoneCount} 个加工区`
                return panel.machining.zoneCount === 0
                    ? zones : `${zones} · ${panel.machining.kindCount} 种零件 · ${panel.machining.pieceCount} 件`
            }
            color: Theme.text2
            font.pixelSize: Theme.fontSmall
        }
    }

    Rectangle {
        width: Theme.lineWidth
        height: parent.height
        color: Theme.border
    }

    // 菜单关闭时会把焦点还给原来的控件，打开对话框要等它关完
    PopupMenu {
        id: zoneMenu

        property int zoneId: 0
        property bool canExport: false

        implicitWidth: Theme.zoneMenuWidth

        MenuEntry {
            text: "重命名、改工艺和材料…"
            iconName: "pencil"
            onTriggered: Qt.callLater(panel.dialogs.editZone, zoneMenu.zoneId)
        }
        MenuEntry {
            text: "导出这个加工区…"
            iconName: "export"
            enabled: zoneMenu.canExport
            onTriggered: Qt.callLater(panel.dialogs.exportZones, zoneMenu.zoneId)
        }
        MenuRule {}
        MenuEntry {
            text: "删除加工区"
            iconName: "trash"
            danger: true
            onTriggered: Qt.callLater(panel.askDeleteZone, zoneMenu.zoneId)
        }
    }

    ConfirmDialog { id: confirmDialog }
}
