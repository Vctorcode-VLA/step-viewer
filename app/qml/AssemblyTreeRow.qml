// 装配树的一行：展开箭头、图标或色块、名称和序号、眼睛
pragma ComponentBehavior: Bound

import QtQuick
import StepViewer

Rectangle {
    id: root

    required property var model // 角色见 AssemblyTree 的 rows
    required property AssemblyTree assembly
    signal menuRequested(Item item, real x, real y)
    signal interacted() // 在这一行上按下了鼠标，焦点应离开搜索框

    readonly property int node: model.nodeIndex
    readonly property bool isSelected: model.selected
    readonly property bool isHidden: model.hidden
    readonly property bool hasEye: model.depth > 0 // 顶层的行没有眼睛

    implicitHeight: Theme.assemblyRowHeight
    radius: Theme.radiusItem
    color: isSelected ? Theme.assemblyRowSelected : Theme.hoverEffects && hover.hovered ? Theme.surface2 : "transparent"

    HoverHandler { id: hover }

    // 选中行左边的色条：整行大小的圆角矩形只露出左边这一条，圆角与行的底色对齐
    Item {
        visible: root.isSelected && width > 0
        width: Theme.assemblyRowSelectedBarWidth
        height: parent.height
        clip: true

        Rectangle {
            width: root.width
            height: parent.height
            radius: root.radius
            color: Theme.accent
        }
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        // 手机上长按是加选。连接之后，长按再松开不算单击，所以电脑上不连接
        Component.onCompleted: {
            if (Theme.phone)
                pressAndHold.connect(() => root.assembly.select(root.node, true))
        }
        onPressed: root.interacted()
        onClicked: mouse => {
            if (mouse.button === Qt.LeftButton) {
                root.assembly.select(root.node, (mouse.modifiers & Qt.ControlModifier) !== 0)
                return
            }
            if (!root.assembly.isSelected(root.node))
                root.assembly.select(root.node, false)
            root.menuRequested(root, mouse.x, mouse.y)
        }
    }

    // 箭头的位置；零件行留空
    Item {
        id: twisty
        x: Theme.space4 + root.model.depth * Theme.assemblyIndent
        width: Theme.treeTwistySize
        height: parent.height

        AppIcon {
            anchors.centerIn: parent
            visible: root.model.isAssembly
            name: root.model.expanded ? "chev-down" : "chev-right"
            size: Theme.treeTwistySize
            color: Theme.text3
        }
        // 手机上箭头太窄，从行的左端到图标的右端都算
        MouseArea {
            anchors.fill: parent
            anchors.leftMargin: Theme.phone ? -twisty.x : -Theme.space2
            anchors.rightMargin: Theme.phone ? -(Theme.treeRowGap + kind.width) : -Theme.space2
            enabled: root.model.isAssembly
            onPressed: root.interacted()
            onClicked: root.assembly.toggleExpanded(root.node)
        }
    }

    Item {
        id: kind
        anchors { left: twisty.right; leftMargin: Theme.treeRowGap }
        width: Theme.assemblyIconSize
        height: parent.height

        AppIcon {
            anchors.centerIn: parent
            visible: root.model.isAssembly
            name: "assembly"
            size: Theme.assemblyIconSize
            color: root.isHidden ? Theme.text3 : root.isSelected ? Theme.accent : Theme.text2
        }
        Rectangle {
            anchors.centerIn: parent
            visible: !root.model.isAssembly
            width: Theme.chipSize
            height: Theme.chipSize
            radius: Theme.chipRadius
            color: root.model.isTransparent ? "transparent" : root.model.swatchColor
            border.width: Theme.lineWidth
            border.color: Theme.chipBorder
            opacity: root.isHidden ? Theme.chipHiddenOpacity : 1

            // 透明的零件画成空心：外面一圈边框不变，颜色与面板接近时也看得出，里面一圈是色块的颜色
            Rectangle {
                anchors.fill: parent
                anchors.margins: Theme.lineWidth
                visible: root.model.isTransparent
                radius: Theme.chipRadius - Theme.lineWidth
                color: "transparent"
                border.width: 2 * Theme.lineWidth
                border.color: root.model.swatchColor
            }
        }
    }

    Item {
        id: label
        anchors {
            left: kind.right
            leftMargin: Theme.treeRowGap
            right: eye.visible ? eye.left : parent.right
            rightMargin: eye.visible ? Theme.treeRowGap : Theme.treeRowEndPadding
        }
        height: parent.height
        clip: true

        FontMetrics {
            id: metrics
            font: nameText.font
        }

        // 匹配的字的底色。名称按纯文本显示，位置用字体度量算；省略掉的部分不画
        Rectangle {
            readonly property real visibleWidth: nameText.truncated
                                                 ? nameText.contentWidth - metrics.advanceWidth("…")
                                                 : nameText.contentWidth
            readonly property real start: metrics.advanceWidth(root.model.name.substring(0, root.model.matchStart))
            readonly property real matched: metrics.advanceWidth(
                root.model.name.substring(root.model.matchStart, root.model.matchStart + root.model.matchLength))

            visible: root.model.matchLength > 0 && width > 0
            anchors.verticalCenter: parent.verticalCenter
            x: start
            width: Math.min(start + matched, visibleWidth) - start
            height: metrics.height
            radius: Theme.matchRadius
            color: Theme.accentMatch
        }

        AppText {
            id: nameText
            width: Math.min(implicitWidth, label.width - (indexText.visible ? indexText.width + Theme.lineWidth : 0))
            height: parent.height
            text: root.model.name
            elide: Text.ElideRight
            maximumLineCount: 1
            color: root.isHidden ? Theme.text3 : root.model.unnamed ? Theme.text2 : Theme.text
            font.weight: root.isSelected ? Font.DemiBold : Font.Normal
        }
        AppText {
            id: indexText
            anchors { left: nameText.right; leftMargin: Theme.lineWidth }
            height: parent.height
            visible: root.model.occurrence > 0
            text: `<${root.model.occurrence}>`
            color: Theme.text3
        }
    }

    IconButton {
        id: eye
        anchors { right: parent.right; rightMargin: Theme.treeRowEndPadding; verticalCenter: parent.verticalCenter }
        visible: root.hasEye && (Theme.phone || hover.hovered || root.isHidden)
        size: Theme.treeEyeSize
        iconSize: Theme.treeEyeIconSize
        iconName: root.isHidden ? "eye-off" : "eye"
        iconColor: Theme.hoverEffects && hover.hovered ? Theme.text2 : Theme.text3
        focusPolicy: Qt.NoFocus
        onPressed: root.interacted()
        onClicked: root.assembly.setHidden(root.node, !root.isHidden)
    }
}
