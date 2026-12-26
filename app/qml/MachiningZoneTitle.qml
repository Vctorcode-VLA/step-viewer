// 加工区一栏里一个加工区的标题：展开箭头、名称、数量和菜单按钮，下面是工艺和材料两个标签。
// 展开的加工区里没有零件时，再下面是怎么放入的提示
import QtQuick
import QtQuick.Shapes
import StepViewer

Item {
    id: root

    required property Item zone // 列表里的这一行，各角色是它的属性
    property string dropText // 正拖到这个加工区上的是什么，例如“3 个文件”；空的 = 没有
    signal toggled()
    signal menuRequested(Item anchor)

    component Tag: Rectangle {
        property alias text: tagText.text
        required property real maximumWidth

        visible: text.length > 0
        width: Math.min(tagText.implicitWidth + 2 * Theme.tagPadding, maximumWidth)
        height: Theme.zoneTagHeight
        radius: Theme.radiusSmall
        color: Theme.surface3

        AppText {
            id: tagText
            anchors { fill: parent; leftMargin: Theme.tagPadding; rightMargin: Theme.tagPadding }
            elide: Text.ElideRight
            color: Theme.text2
            font.pixelSize: Theme.fontTiny
        }
    }

    // 不看 hint.visible：这一栏隐藏时它是 false，行高跟着变会丢掉列表的滚动位置
    readonly property bool showsHint: zone.expanded && zone.kindCount === 0
    implicitHeight: showsHint ? hint.y + hint.height + Theme.space4 : tags.y + tags.height + Theme.space4

    MouseArea {
        anchors.fill: parent
        onClicked: root.toggled()
    }

    AppIcon {
        id: twisty
        anchors { left: parent.left; leftMargin: Theme.space8; verticalCenter: nameText.verticalCenter }
        name: root.zone.expanded ? "chev-down" : "chev-right"
        size: Theme.iconSmall
        color: Theme.text3
    }
    AppText {
        id: nameText
        anchors { left: parent.left; leftMargin: Theme.zoneTextIndent; right: countText.left; rightMargin: Theme.space6 }
        height: Theme.zoneTitleHeight
        text: root.zone.name
        elide: Text.ElideRight
        font.weight: Font.DemiBold
    }
    AppText {
        id: countText
        anchors { right: moreButton.left; rightMargin: Theme.space6; verticalCenter: nameText.verticalCenter }
        text: root.zone.kindCount > 0 ? `${root.zone.kindCount} 种 · ${root.zone.pieceCount} 件` : "空的"
        color: Theme.text2
        font.pixelSize: Theme.fontSmall
    }
    IconButton {
        id: moreButton
        anchors { right: parent.right; rightMargin: Theme.space6; verticalCenter: nameText.verticalCenter }
        size: Theme.smallIconButton
        iconName: "more"
        iconColor: Theme.text3
        onClicked: root.menuRequested(moreButton)
    }

    Row {
        id: tags
        anchors {
            left: nameText.left
            right: parent.right
            rightMargin: Theme.space10
            top: nameText.bottom
        }
        height: Theme.zoneTagHeight
        spacing: Theme.space6
        visible: root.dropText.length === 0

        Tag {
            text: root.zone.process
            maximumWidth: (tags.width - tags.spacing) / 2
        }
        Tag {
            text: root.zone.material
            maximumWidth: (tags.width - tags.spacing) / 2
        }
    }
    // 拖动经过时占用标签的位置，卡片的高度不变
    Row {
        anchors { left: tags.left; verticalCenter: tags.verticalCenter }
        spacing: Theme.space6
        visible: root.dropText.length > 0

        AppIcon {
            anchors.verticalCenter: parent.verticalCenter
            name: "import"
            size: Theme.iconSmall
            color: Theme.accent
        }
        AppText {
            width: Math.min(implicitWidth, tags.width - Theme.iconSmall - Theme.space6)
            text: `松开，把 ${root.dropText}放进“${root.zone.name}”`
            elide: Text.ElideRight
            color: Theme.accent
            font.pixelSize: Theme.fontSmall
            font.weight: Font.DemiBold
        }
    }

    Item {
        id: hint
        anchors {
            left: parent.left
            leftMargin: Theme.space10
            right: parent.right
            rightMargin: Theme.space10
            top: tags.bottom
            topMargin: Theme.space8
        }
        height: hintText.height
        visible: root.showsHint

        Shape {
            anchors.fill: parent
            preferredRendererType: Shape.CurveRenderer

            ShapePath {
                strokeColor: Theme.borderStrong
                strokeWidth: Theme.lineWidth
                strokeStyle: ShapePath.DashLine
                dashPattern: Theme.zoneHintDashes
                fillColor: "transparent"

                PathRectangle {
                    x: Theme.lineWidth / 2
                    y: Theme.lineWidth / 2
                    width: hint.width - Theme.lineWidth
                    height: hint.height - Theme.lineWidth
                    radius: Theme.radiusGroup
                }
            }
        }
        AppText {
            id: hintText
            width: parent.width
            padding: Theme.space8
            topPadding: Theme.zoneHintPadding
            bottomPadding: Theme.zoneHintPadding
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            text: "把文件或零件拖到这里，\n或在它们上面点右键选“加入加工区”"
            color: Theme.text3
            font.pixelSize: Theme.fontSmall
        }
    }
}
