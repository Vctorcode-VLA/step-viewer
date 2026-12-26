// 新建加工区，或修改它的名称、工艺和材料。失败时（例如重名）留在对话框里显示原因
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import StepViewer

AppDialog {
    id: dialog

    required property MachiningZones machining
    property int zoneId: 0 // 0 = 新建
    property var whenCreated: null // 新建后调用的函数 (zoneId)，用来放入文件或零件；可以没有
    property string process
    property string material
    property bool nameFollowsProcess: false // 新建时名称还没有手工改过，跟着所选的工艺变
    property string failure
    signal manageRequested()

    function create(callback) {
        zoneId = 0
        whenCreated = callback
        process = machining.processes[0]?.name ?? ""
        material = machining.materials[0]?.name ?? ""
        nameFollowsProcess = true
        start(process)
    }

    function edit(id) {
        const zone = machining.zones.find(item => item.zoneId === id)
        if (!zone)
            return
        zoneId = id
        whenCreated = null
        process = zone.process
        material = zone.material
        nameFollowsProcess = false
        start(zone.name)
    }

    function start(name) {
        failure = ""
        input.text = name
        open()
        input.forceActiveFocus()
        input.selectAll()
    }

    function pickProcess(name) {
        process = name
        if (nameFollowsProcess) {
            failure = ""
            input.text = name
            input.selectAll()
        }
    }

    title: zoneId === 0 ? "新建加工区" : "修改加工区"

    onAccepted: {
        let newId = 0
        let succeeded
        if (zoneId === 0) {
            newId = machining.createZone(input.text, process, material)
            succeeded = newId !== 0
        } else {
            succeeded = machining.updateZone(zoneId, input.text, process, material)
        }
        if (!succeeded) {
            failure = machining.errorText
            machining.clearError()
            return
        }
        close()
        if (newId !== 0) {
            AppSettings.machiningPanelVisible = true
            if (whenCreated)
                whenCreated(newId)
        }
    }

    component Field: Item {
        id: field

        property string label
        default property alias fieldData: slot.data

        width: parent.width
        height: Theme.space16 + Theme.controlHeight

        AppText {
            anchors { left: parent.left; verticalCenter: slot.verticalCenter }
            width: Theme.settingsLabelWidth
            text: field.label
            color: Theme.text2
        }
        Item {
            id: slot
            anchors {
                left: parent.left
                leftMargin: Theme.settingsLabelWidth + Theme.space10
                right: parent.right
                bottom: parent.bottom
            }
            height: Theme.controlHeight
        }
    }

    // 显示当前值的按钮，点开是候选清单
    component OptionPicker: Button {
        id: picker

        property string value
        property var options: []
        signal picked(string name)
        signal manageRequested()

        anchors.fill: parent
        padding: 0
        leftPadding: Theme.space10
        rightPadding: Theme.space8
        focusPolicy: Qt.TabFocus
        Keys.onReturnPressed: clicked()
        Keys.onEnterPressed: clicked()
        onClicked: menu.visible ? menu.close() : menu.open()

        contentItem: Item {
            AppText {
                anchors { left: parent.left; right: arrow.left; rightMargin: Theme.space6; verticalCenter: parent.verticalCenter }
                text: picker.value || "（无）"
                elide: Text.ElideRight
                color: picker.value ? Theme.text : Theme.text3
            }
            AppIcon {
                id: arrow
                anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                name: "chev-down"
                size: Theme.iconSmall
                color: Theme.text3
            }
        }
        background: Rectangle {
            radius: Theme.radiusControl
            color: picker.down ? Theme.surface3 : picker.hovered ? Theme.surface2 : Theme.surface
            border.width: picker.visualFocus ? 2 * Theme.lineWidth : Theme.lineWidth
            border.color: picker.visualFocus ? Theme.accent : Theme.borderStrong
        }

        PopupMenu {
            id: menu
            y: picker.height + Theme.space6
            implicitWidth: picker.width
            closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent

            Instantiator {
                model: picker.options
                delegate: MenuEntry {
                    id: entry

                    required property var modelData

                    // 条目里的文字不会自己省略
                    readonly property TextMetrics metrics: TextMetrics {
                        font.pixelSize: Theme.fontBody
                        text: entry.modelData.name
                        elide: Text.ElideRight
                        elideWidth: menu.availableWidth - 2 * Theme.menuEntryPadding - Theme.menuIconSize
                                    - Theme.menuEntryGap
                    }

                    text: metrics.elidedText
                    iconName: modelData.name === picker.value ? "check" : ""
                    onTriggered: picker.picked(modelData.name)
                }
                onObjectAdded: (index, object) => menu.insertItem(index, object)
                onObjectRemoved: (index, object) => menu.removeItem(object)
            }
            MenuRule {}
            MenuEntry {
                text: "管理清单…"
                iconName: "settings"
                onTriggered: Qt.callLater(picker.manageRequested) // 等菜单关完
            }
        }
    }

    Field {
        label: "名称"

        InputField {
            id: input
            anchors.fill: parent
            maximumLength: 60
            placeholderText: "加工区名称"
            onTextEdited: {
                dialog.nameFollowsProcess = false
                dialog.failure = ""
            }
        }
    }
    Field {
        label: "工艺"

        OptionPicker {
            value: dialog.process
            options: dialog.machining.processes
            onPicked: name => dialog.pickProcess(name)
            onManageRequested: dialog.manageRequested()
        }
    }
    Field {
        label: "材料"

        OptionPicker {
            value: dialog.material
            options: dialog.machining.materials
            onPicked: name => dialog.material = name
            onManageRequested: dialog.manageRequested()
        }
    }
    AppText {
        width: parent.width
        leftPadding: Theme.settingsLabelWidth + Theme.space10
        topPadding: Theme.space6
        wrapMode: Text.Wrap
        text: "名称就是导出时的文件夹名。区里的零件都用这里选的工艺和材料。"
        color: Theme.text3
        font.pixelSize: Theme.fontSmall
    }
    AppText {
        width: parent.width
        leftPadding: Theme.settingsLabelWidth + Theme.space10
        topPadding: Theme.space6
        visible: text.length > 0
        wrapMode: Text.Wrap
        text: dialog.failure
        color: Theme.danger
        font.pixelSize: Theme.fontSmall
    }

    footerData: [
        DialogButton {
            text: "取消"
            onClicked: dialog.close()
        },
        DialogButton {
            text: dialog.zoneId === 0 ? "新建" : "保存"
            kind: "primary"
            onClicked: dialog.accept()
        }
    ]
}
