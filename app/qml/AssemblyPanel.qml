// 装配树面板：搜索框、树的列表、底部状态行。树的内容和状态都在 AssemblyTree 里
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import StepViewer

Rectangle {
    id: root

    required property AssemblyTree assembly
    readonly property bool searchEditing: search.editing
    readonly property string searchTerm: assembly.searchText.trim()
    signal interacted() // 在面板上操作，焦点应离开搜索框
    signal menuRequested(Item item, real x, real y) // 位置是 item 里的坐标
    signal dragStarted(int node, string name, DragHandler handler)

    function focusSearch() {
        search.focusInput()
    }

    color: Theme.surface
    onVisibleChanged: {
        if (!visible)
            search.releaseFocus() // 看不见的框不能继续接收按键
    }

    SearchBox {
        id: search
        anchors {
            left: parent.left
            leftMargin: Theme.space10
            right: parent.right
            rightMargin: Theme.space10 + Theme.lineWidth
            top: parent.top
            topMargin: Theme.space10
        }
        value: root.assembly.searchText
        placeholderText: "搜索零件"
        keyHint: "Ctrl+F"
        onValueEdited: text => root.assembly.searchText = text
        onDismissed: root.interacted()
    }

    // 右边多出的部分留给滚动条
    ListView {
        id: list
        anchors {
            left: parent.left
            leftMargin: Theme.space6
            right: parent.right
            rightMargin: Theme.lineWidth
            top: search.bottom
            topMargin: Theme.space8
            bottom: footer.top
            bottomMargin: Theme.space6
        }
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        acceptedButtons: Qt.NoButton // 按住左键拖动的是零件。滚轮、滚动条和触摸滑动照常滚动
        model: root.assembly.rows
        ScrollBar.vertical: ScrollThumb {}

        delegate: AssemblyTreeRow {
            id: row

            width: list.width - Theme.space6
            assembly: root.assembly
            onMenuRequested: (item, x, y) => root.menuRequested(item, x, y)
            onInteracted: root.interacted()

            FileDragHandler {
                id: dragHandler
                onActiveChanged: {
                    if (active)
                        root.dragStarted(row.node, row.model.name, dragHandler)
                }
            }
        }

        // 行自己会通知，这里管行以外的空白处
        TapHandler {
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            onPressedChanged: {
                if (pressed)
                    root.interacted()
            }
        }
    }

    AppText {
        anchors { left: list.left; right: list.right; top: list.top }
        visible: root.searchTerm.length > 0 && root.assembly.matchCount === 0
        padding: Theme.space16
        topPadding: Theme.emptyMatchPadding
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        text: `没有名称包含“${root.searchTerm}”的零件`
        color: Theme.text3
        font.pixelSize: Theme.fontSmall
    }

    Item {
        id: footer
        anchors { left: parent.left; right: parent.right; rightMargin: Theme.lineWidth; bottom: parent.bottom }
        height: Theme.panelFooterHeight

        Rectangle {
            width: parent.width
            height: Theme.lineWidth
            color: Theme.border
        }
        AppText {
            anchors {
                left: parent.left
                leftMargin: Theme.space14
                right: showAllButton.visible ? showAllButton.left : parent.right
                rightMargin: Theme.space6
                verticalCenter: parent.verticalCenter
            }
            text: {
                const tree = root.assembly
                if (root.searchTerm.length > 0)
                    return `${tree.matchCount} 个匹配`
                if (tree.isolating)
                    return `孤立中 · 显示 ${tree.shownCount} 个实例`
                const hidden = tree.hiddenCount > 0 ? ` · 已隐藏 ${tree.hiddenCount}` : ""
                return `实例 ${tree.instanceCount}${hidden}`
            }
            elide: Text.ElideRight
            color: Theme.text2
            font.pixelSize: Theme.fontSmall
        }
        ActionButton {
            id: showAllButton
            anchors { right: parent.right; rightMargin: Theme.space6; verticalCenter: parent.verticalCenter }
            // 搜索和孤立时只写状态
            visible: root.searchTerm.length === 0 && !root.assembly.isolating
            implicitHeight: Theme.smallButtonHeight
            leftPadding: Theme.smallButtonPadding
            rightPadding: Theme.smallButtonPadding
            fontSize: Theme.fontSmall
            kind: "ghost"
            text: "显示全部"
            enabled: root.assembly.hiddenCount > 0
            onClicked: root.assembly.showAll()
        }
    }

    Rectangle {
        anchors.right: parent.right
        width: Theme.lineWidth
        height: parent.height
        color: Theme.border
    }

    Connections {
        target: root.assembly
        function onRevealRequested(row, selected) {
            if (!selected)
                return // 按着 Ctrl 取消掉的，列表不动
            list.forceLayout() // 刚展开的行要先排好
            list.positionViewAtIndex(row, ListView.Center) // 靠近开头或末尾时停在边界
            list.contentY = Math.round(list.contentY) // 列表的高是奇数时，居中会停在半个像素上，字发虚
        }
    }
}
