// 手机的装配树面板：搜索框、“显示全部”、拉满和收回的箭头、树的列表
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import StepViewer

Rectangle {
    id: root

    required property AssemblyTree assembly
    property bool landscape: false // 横屏时在左边一列，没有箭头
    property bool full: false // 竖屏时拉满
    property real bottomReserve: 0 // 列表底部让给选择条的高度
    readonly property string searchTerm: assembly.searchText.trim()
    signal interacted() // 在面板上操作，焦点应离开搜索框
    signal fullToggled()

    color: Theme.surface
    onVisibleChanged: {
        if (!visible)
            search.releaseFocus() // 看不见的框不能继续接收按键
    }

    MouseArea {
        anchors.fill: parent
        z: -1
    }

    Rectangle {
        id: topLine
        width: parent.width
        height: visible ? Theme.lineWidth : 0
        visible: !root.landscape && !root.full
        color: Theme.border
    }

    Item {
        id: header
        anchors {
            left: parent.left
            leftMargin: Theme.space12
            right: parent.right
            rightMargin: Theme.space8
            top: topLine.bottom
            topMargin: Theme.space8
        }
        height: root.landscape ? Theme.compactSearchHeight : Theme.touchHeight

        SearchBox {
            id: search
            anchors {
                left: parent.left
                right: showAllButton.left
                rightMargin: Theme.space6
                verticalCenter: parent.verticalCenter
            }
            height: Theme.compactSearchHeight
            value: root.assembly.searchText
            placeholderText: "搜索零件"
            countText: root.searchTerm.length > 0 ? `${root.assembly.matchCount} 个匹配` : ""
            onValueEdited: text => root.assembly.searchText = text
            onDismissed: root.interacted()
        }
        ActionButton {
            id: showAllButton
            anchors {
                right: toggle.visible ? toggle.left : parent.right
                rightMargin: toggle.visible ? Theme.space2 : 0
                verticalCenter: parent.verticalCenter
            }
            // 画出的高度比可点的范围矮
            implicitHeight: Theme.touchHeight
            topInset: (Theme.touchHeight - Theme.smallButtonHeight) / 2
            bottomInset: topInset
            leftPadding: Theme.smallButtonPadding
            rightPadding: Theme.smallButtonPadding
            fontSize: Theme.fontSmall
            fontWeight: Font.DemiBold
            kind: "ghost"
            ghostColor: Theme.accent
            text: "显示全部"
            enabled: root.assembly.hiddenCount > 0
            onClicked: {
                root.interacted()
                root.assembly.showAll()
            }
        }
        IconButton {
            id: toggle
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            visible: !root.landscape
            iconName: root.full ? "chev-down" : "chev-up"
            tip: root.full ? "收起" : "展开"
            onClicked: {
                root.interacted()
                root.fullToggled()
            }
        }
    }

    // 右边多出的部分留给滚动条
    ListView {
        id: list

        property int pressedRow: -1

        // 选择条出现时列表变矮，刚点的那一行不能落到它后面
        function keepPressedRow() {
            forceLayout()
            returnToBounds()
            if (root.bottomReserve > 0 && pressedRow >= 0 && pressedRow < count)
                positionViewAtIndex(pressedRow, ListView.Contain)
            pressedRow = -1 // 只管这一次；行号在展开、收起、搜索之后会指向别的行
        }

        anchors {
            left: parent.left
            leftMargin: Theme.space8
            right: parent.right
            top: header.bottom
            topMargin: Theme.space6
            bottom: parent.bottom
            bottomMargin: root.bottomReserve
        }
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: root.assembly.rows
        ScrollBar.vertical: ScrollThumb {}
        onHeightChanged: Qt.callLater(keepPressedRow)
        onMovementStarted: pressedRow = -1 // 按在行上是为了滑动，不是点它

        delegate: AssemblyTreeRow {
            required property int index

            width: list.width - Theme.space8
            assembly: root.assembly
            onInteracted: {
                list.pressedRow = index
                root.interacted()
            }
        }

        // 行自己会通知，这里管行以外的空白处
        TapHandler {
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

    Connections {
        target: root.assembly
        function onRevealRequested(row) {
            list.pressedRow = row // 之后列表再变矮时也保持可见
            list.forceLayout() // 刚展开的行要先排好
            list.positionViewAtIndex(row, ListView.Contain)
        }
    }
}
