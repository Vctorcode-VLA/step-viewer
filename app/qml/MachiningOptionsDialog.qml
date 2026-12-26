// 工艺和材料的候选清单：左右两列，添加和改名都在原地输入
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import StepViewer

AppDialog {
    id: dialog

    required property MachiningZones machining
    property int editingKind: -1 // 正在哪一列里输入：0 工艺，1 材料，-1 没有
    property int editingId: 0    // 正在改名的那一项，0 = 正在添加
    property string editingName  // 它原来的名称
    property bool saving: false
    property string failure

    function show() {
        editingKind = -1
        failure = ""
        open()
    }

    function startEdit(kind, optionId, name) {
        finishEdit()
        editingId = optionId
        editingName = name
        editingKind = kind
    }

    // 把焦点从输入框收回来，正在输入的内容由此保存
    function finishEdit() {
        contentItem.forceActiveFocus()
        editingKind = -1
    }

    // byKey：按回车确认的。这时没能保存就留着输入框接着改，点到别处时不留
    function commit(name, byKey) {
        if (editingKind < 0 || saving) // 输入框失去焦点和收起时会再来一次
            return
        failure = ""
        const newName = name.trim()
        if (newName.length > 0 && newName !== editingName) {
            saving = true // 保存后清单会重建
            const succeeded = editingId === 0 ? machining.addOption(editingKind, newName) !== 0
                                              : machining.renameOption(editingId, newName)
            saving = false
            if (!succeeded) {
                failure = machining.errorText
                machining.clearError()
                if (byKey)
                    return
            }
        }
        editingKind = -1
        if (byKey)
            contentItem.forceActiveFocus()
    }

    function remove(optionId) {
        failure = ""
        finishEdit()
        if (!machining.deleteOption(optionId)) {
            failure = machining.errorText
            machining.clearError()
        }
    }

    title: "工艺和材料"
    closable: true
    width: Theme.machiningDialogWidth
    // 正在输入时 Esc 只放弃这次输入
    closePolicy: editingKind >= 0 ? Popup.NoAutoClose : Popup.CloseOnEscape

    Component {
        id: nameField

        RenameField {
            implicitHeight: Theme.compactControlHeight
            font.weight: Font.Normal
            maximumLength: 40
            placeholderText: "名称"
            initialText: dialog.editingName
            onCommitted: text => dialog.commit(text, activeFocus)
            onCancelled: {
                dialog.failure = ""
                dialog.editingKind = -1
                dialog.contentItem.forceActiveFocus()
            }
            onTextEdited: dialog.failure = ""
        }
    }

    Row {
        topPadding: Theme.dialogInputGap
        spacing: Theme.optionColumnGap

        Repeater {
            model: [{ kind: 0, heading: "工艺" }, { kind: 1, heading: "材料" }]

            delegate: Column {
                id: column

                required property var modelData
                readonly property int kind: modelData.kind
                readonly property var options: kind === 0 ? dialog.machining.processes : dialog.machining.materials
                readonly property bool adding: dialog.editingKind === kind && dialog.editingId === 0

                width: (dialog.availableWidth - Theme.optionColumnGap) / 2
                spacing: Theme.space6

                onAddingChanged: {
                    if (adding)
                        Qt.callLater(list.showEnd)
                }

                Item {
                    width: parent.width
                    height: addButton.height

                    AppText {
                        anchors.verticalCenter: parent.verticalCenter
                        text: column.modelData.heading
                        font.weight: Font.DemiBold
                    }
                    ActionButton {
                        id: addButton
                        anchors.right: parent.right
                        implicitHeight: Theme.smallButtonHeight
                        leftPadding: Theme.smallButtonPadding
                        rightPadding: Theme.smallButtonPadding
                        kind: "ghost"
                        iconName: "plus"
                        text: "添加"
                        onClicked: dialog.startEdit(column.kind, 0, "")
                    }
                }

                Rectangle {
                    width: parent.width
                    height: list.height + 2 * (Theme.space4 + Theme.lineWidth)
                    radius: Theme.radiusGroup
                    color: "transparent"
                    border.width: Theme.lineWidth
                    border.color: Theme.border

                    Flickable {
                        id: list

                        function showEnd() {
                            contentY = Math.max(0, contentHeight - height)
                        }

                        x: Theme.space4 + Theme.lineWidth
                        y: x
                        width: parent.width - 2 * x
                        height: Math.min(contentHeight, Theme.pickerMaxHeight)
                        contentHeight: Math.max(rows.height, Theme.optionRowHeight) // 清单空了也留一行的高
                        clip: contentHeight > height // 不超出时不裁，免得切掉输入框的外框
                        boundsBehavior: Flickable.StopAtBounds
                        acceptedButtons: Qt.NoButton
                        ScrollBar.vertical: ScrollThumb {}

                        Column {
                            id: rows
                            width: parent.width

                            Repeater {
                                model: column.options

                                delegate: Item {
                                    id: optionRow

                                    required property var modelData
                                    readonly property bool renaming: dialog.editingKind === column.kind
                                                                     && dialog.editingId === modelData.optionId

                                    width: rows.width
                                    height: Theme.optionRowHeight

                                    AppText {
                                        anchors {
                                            left: parent.left
                                            leftMargin: Theme.space8
                                            right: buttons.left
                                            rightMargin: Theme.space6
                                            verticalCenter: parent.verticalCenter
                                        }
                                        visible: !optionRow.renaming
                                        text: optionRow.modelData.name
                                        elide: Text.ElideRight
                                    }
                                    Loader {
                                        anchors {
                                            left: parent.left
                                            right: buttons.left
                                            rightMargin: Theme.space6
                                            verticalCenter: parent.verticalCenter
                                        }
                                        active: optionRow.renaming
                                        sourceComponent: nameField
                                    }
                                    Row {
                                        id: buttons
                                        anchors { right: parent.right; rightMargin: Theme.space4; verticalCenter: parent.verticalCenter }
                                        spacing: Theme.space2

                                        IconButton {
                                            size: Theme.smallIconButton
                                            iconSize: Theme.iconSmall
                                            iconName: "pencil"
                                            iconColor: Theme.text3
                                            tip: "改名"
                                            onClicked: dialog.startEdit(column.kind, optionRow.modelData.optionId,
                                                                      optionRow.modelData.name)
                                        }
                                        IconButton {
                                            size: Theme.smallIconButton
                                            iconSize: Theme.iconSmall
                                            iconName: "trash"
                                            iconColor: Theme.text3
                                            tip: "删除"
                                            onClicked: dialog.remove(optionRow.modelData.optionId)
                                        }
                                    }
                                }
                            }
                            Item {
                                width: rows.width
                                height: Theme.optionRowHeight
                                visible: column.adding

                                Loader {
                                    anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter }
                                    active: column.adding
                                    sourceComponent: nameField
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    AppText {
        width: parent.width
        topPadding: Theme.space10
        visible: text.length > 0
        wrapMode: Text.Wrap
        text: dialog.failure
        color: Theme.danger
        font.pixelSize: Theme.fontSmall
    }
    AppText {
        width: parent.width
        topPadding: Theme.space10
        wrapMode: Text.Wrap
        text: "清单只是供选择的候选项。在这里改名或删除，不影响已经建好的加工区。"
        color: Theme.text3
        font.pixelSize: Theme.fontSmall
    }
}
