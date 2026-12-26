// 加工区里的一个零件：缩略图、名称、来源和备注、数量，光标停在行上时有移除按钮。数量和备注直接在行上改
pragma ComponentBehavior: Bound

import QtQuick
import StepViewer

Item {
    id: root

    required property Item item // 列表里的这一行，各角色是它的属性
    readonly property int quantity: item.quantity
    property bool editingNote: false
    readonly property bool hasNote: item.note.length > 0
    // 没有备注时，光标停在行上才出现“添加备注”
    readonly property bool offersNote: !hasNote && !editingNote && hover.hovered
    signal quantityCommitted(int quantity)
    signal noteCommitted(string note)
    signal removeRequested()
    signal inputFocused(Item input) // 行上的一个输入框得到了焦点
    signal finished() // 焦点应离开这一行

    // 放弃没提交的文字
    function showQuantity() {
        quantityField.text = String(quantity)
    }

    // 无效的输入恢复原值
    function commitQuantity() {
        const entered = Number(quantityField.text) // 空的是 0
        if (entered >= 1 && entered !== quantity)
            quantityCommitted(entered)
        showQuantity()
    }

    function commitNote(text) {
        if (!editingNote) // 输入框收起时会再来一次
            return
        editingNote = false
        if (text.trim() !== item.note)
            noteCommitted(text)
    }

    onQuantityChanged: {
        if (!quantityField.activeFocus)
            showQuantity()
    }

    implicitHeight: Math.max(Theme.machiningItemMinHeight, texts.height + 2 * Theme.space4)

    component NoteLink: AppText {
        id: noteLink

        signal clicked()

        color: Theme.accent
        font.pixelSize: Theme.fontSmall
        text: "添加备注"

        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: noteLink.clicked()
        }
    }

    HoverHandler { id: hover }

    // 点在行的空白处时，正在改的数量或备注由此确认
    MouseArea {
        anchors.fill: parent
        onPressed: root.finished()
    }

    Rectangle {
        anchors.fill: parent
        visible: hover.hovered
        radius: Theme.radiusControl
        color: Theme.surface2
    }

    Rectangle {
        id: thumb
        anchors { left: parent.left; leftMargin: Theme.space6; verticalCenter: parent.verticalCenter }
        width: Theme.machiningThumbWidth
        height: Theme.machiningThumbHeight
        radius: Theme.radiusItem
        color: hover.hovered ? Theme.surface3 : Theme.surface2

        Image {
            id: image
            anchors.centerIn: parent
            width: Theme.machiningImageWidth
            height: Theme.machiningImageHeight
            visible: String(source).length > 0
            source: root.item.thumbnailUrl
            fillMode: Image.PreserveAspectFit
            asynchronous: true
            mipmap: true
        }
        AppIcon {
            anchors.centerIn: parent
            visible: !image.visible
            name: "cube"
            color: Theme.text3
        }
    }

    Column {
        id: texts
        anchors {
            left: thumb.right
            leftMargin: Theme.space8
            right: quantityField.left
            rightMargin: Theme.space8
            verticalCenter: parent.verticalCenter
        }

        AppText {
            width: parent.width
            text: root.item.name
            elide: Text.ElideRight
        }
        // 有来源时“添加备注”放在来源的右边，行高不变
        Item {
            width: parent.width
            height: originText.height
            visible: root.item.origin.length > 0

            AppText {
                id: originText
                anchors { left: parent.left; right: originNoteLink.visible ? originNoteLink.left : parent.right }
                anchors.rightMargin: originNoteLink.visible ? Theme.space6 : 0
                text: `来自 ${root.item.origin}`
                elide: Text.ElideRight
                color: Theme.text3
                font.pixelSize: Theme.fontSmall
            }
            NoteLink {
                id: originNoteLink
                anchors.right: parent.right
                visible: root.offersNote
                onClicked: root.editingNote = true
            }
        }
        NoteLink {
            visible: root.offersNote && root.item.origin.length === 0
            onClicked: root.editingNote = true
        }
        AppText {
            width: parent.width
            visible: root.hasNote && !root.editingNote
            text: root.item.note.replace(/\s+/g, " ")
            elide: Text.ElideRight
            color: Theme.text2
            font.pixelSize: Theme.fontSmall

            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: root.editingNote = true
            }
        }
        Loader {
            x: -Theme.space8 - Theme.lineWidth // 框里的字与名称对齐
            width: parent.width - x
            active: root.editingNote
            visible: active
            sourceComponent: RenameField {
                id: noteField
                implicitHeight: Theme.noteFieldHeight
                font.pixelSize: Theme.fontSmall
                font.weight: Font.Normal
                maximumLength: 200
                initialText: root.item.note
                onActiveFocusChanged: {
                    if (activeFocus)
                        root.inputFocused(noteField)
                }
                onCommitted: text => {
                    const byKey = activeFocus // 点到别处而确认的，焦点已经在别处了
                    root.commitNote(text)
                    if (byKey)
                        root.finished()
                }
                onCancelled: {
                    root.editingNote = false
                    root.finished()
                }
            }
        }
    }

    InputField {
        id: quantityField
        anchors { right: removeButton.left; rightMargin: Theme.space4; verticalCenter: parent.verticalCenter }
        width: Theme.quantityWidth
        implicitHeight: Theme.compactControlHeight
        leftPadding: Theme.space4
        rightPadding: Theme.space4
        horizontalAlignment: TextInput.AlignHCenter
        font.features: { "tnum": 1 } // 等宽数字
        maximumLength: 4
        validator: RegularExpressionValidator { regularExpression: /[0-9]*/ }

        Component.onCompleted: root.showQuantity()
        onActiveFocusChanged: {
            if (activeFocus) {
                root.inputFocused(quantityField)
                Qt.callLater(() => quantityField.selectAll()) // 点进来时，光标在这之后才放好
            } else {
                root.commitQuantity()
            }
        }
        Keys.onReturnPressed: root.finished() // 失去焦点时提交
        Keys.onEnterPressed: root.finished()
        Keys.onEscapePressed: {
            root.showQuantity()
            root.finished()
        }
    }

    IconButton {
        id: removeButton
        anchors { right: parent.right; rightMargin: Theme.space2; verticalCenter: parent.verticalCenter }
        size: Theme.smallIconButton
        iconSize: Theme.iconSmall
        visible: hover.hovered
        iconName: "close"
        iconColor: Theme.text3
        tip: "从加工区里移走"
        onClicked: root.removeRequested()
    }
}
