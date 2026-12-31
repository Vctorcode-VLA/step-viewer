// 手机上选中零件后的选择条：取消选择、名称和序号、隐藏或显示、孤立、透明或取消透明、缩放。
// 宽度由使用者给，按内容定宽时取 implicitWidth
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import StepViewer

Rectangle {
    id: root

    required property AssemblyTree assembly
    property bool nameShown: true // 横屏装配树开着时放不下名称和序号
    signal zoomRequested()

    component SelectionAction: AbstractButton {
        id: action

        property string iconName
        readonly property color contentColor: enabled ? Theme.text : Theme.borderStrong

        implicitWidth: Math.max(Theme.selectionActionSize,
                                label.implicitWidth + 2 * Theme.selectionActionPadding)
        implicitHeight: Theme.selectionActionSize
        focusPolicy: Qt.TabFocus

        background: Rectangle {
            radius: Theme.iconButtonRadius
            color: action.down ? Theme.surface3 : "transparent"
        }
        contentItem: Item {
            Column {
                anchors.centerIn: parent
                spacing: Theme.selectionActionGap

                AppIcon {
                    anchors.horizontalCenter: parent.horizontalCenter
                    name: action.iconName
                    size: Theme.selectionActionIconSize
                    color: action.contentColor
                }
                AppText {
                    id: label
                    anchors.horizontalCenter: parent.horizontalCenter
                    height: Theme.toolLabelLine
                    text: action.text
                    color: action.enabled ? Theme.text2 : Theme.borderStrong
                    font.pixelSize: Theme.fontToolLabel
                }
            }
        }
    }

    implicitWidth: closeButton.width + nameText.implicitWidth + indexText.implicitWidth + Theme.selectionNameMargin
                   + actions.width + Theme.selectionBarEndPadding + 2 * Theme.lineWidth
    implicitHeight: Theme.selectionBarHeight
    radius: Theme.radiusCard
    color: Theme.surface
    border.width: Theme.lineWidth
    border.color: Theme.border

    DropShadow {}

    // 点在条的空白处不能穿到下面去
    MouseArea {
        anchors.fill: parent
        z: -1
    }

    IconButton {
        id: closeButton
        anchors { left: parent.left; leftMargin: Theme.lineWidth; verticalCenter: parent.verticalCenter }
        iconName: "close"
        tip: "取消选择"
        onClicked: root.assembly.clearSelection()
    }

    Item {
        id: nameArea
        visible: root.nameShown
        anchors {
            left: closeButton.right
            right: actions.left
            rightMargin: Theme.selectionNameMargin
            top: parent.top
            bottom: parent.bottom
        }

        AppText {
            id: nameText
            width: Math.max(0, Math.min(implicitWidth, nameArea.width - indexText.implicitWidth))
            height: parent.height
            text: root.assembly.selectionLabel
            elide: Text.ElideRight
            maximumLineCount: 1
            font.weight: Font.DemiBold
        }
        AppText {
            id: indexText
            x: Math.ceil(nameText.contentWidth) // 名称省略后，序号紧跟省略号
            height: parent.height
            text: root.assembly.selectionOccurrence > 0 ? `<${root.assembly.selectionOccurrence}>` : ""
            color: Theme.text3
        }
    }

    Row {
        id: actions
        anchors {
            right: parent.right
            rightMargin: Theme.selectionBarEndPadding + Theme.lineWidth
            verticalCenter: parent.verticalCenter
        }

        SelectionAction {
            iconName: root.assembly.selectionAllHidden ? "eye" : "eye-off"
            text: root.assembly.selectionAllHidden ? "显示" : "隐藏"
            onClicked: root.assembly.setSelectionHidden(!root.assembly.selectionAllHidden)
        }
        SelectionAction {
            iconName: "isolate"
            text: "孤立"
            onClicked: root.assembly.isolateSelection()
        }
        SelectionAction {
            implicitWidth: Theme.selectionToggleWidth
            iconName: root.assembly.selectionAllTransparent ? "opaque" : "transparent"
            text: root.assembly.selectionAllTransparent ? "取消透明" : "透明"
            enabled: !root.assembly.selectionAllHidden
            onClicked: root.assembly.setSelectionTransparent(!root.assembly.selectionAllTransparent)
        }
        SelectionAction {
            iconName: "zoom-sel"
            text: "缩放"
            enabled: !root.assembly.selectionAllHidden
            onClicked: root.zoomRequested()
        }
    }
}
